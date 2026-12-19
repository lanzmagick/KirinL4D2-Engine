#include "kirin/source_compiler.hpp"
#include <algorithm>
#include <array>
#include <chrono>
#include <cctype>
#include <cerrno>
#include <cstring>
#include <exception>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <locale>
#include <sstream>
#include <string>
#include <system_error>
#include <thread>
#include <utility>
#include <vector>
#if defined(_WIN32)
#  define NOMINMAX
#  include <windows.h>
#else
#  include <fcntl.h>
#  include <sys/types.h>
#  include <sys/wait.h>
#  include <unistd.h>
#  include <signal.h>
#endif

namespace kirin::source {
namespace {
namespace fs=std::filesystem;
constexpr std::uint32_t kDefaultTimeout=900000;
constexpr std::uint32_t kMaxTimeout=900000;
constexpr std::uintmax_t kMaxQcBytes=1024*1024;
constexpr std::size_t kMaxQcLine=64*1024;

std::string lower(std::string value){
 std::transform(value.begin(),value.end(),value.begin(),
  [](unsigned char c){return static_cast<char>(std::tolower(c));});
 return value;
}
bool inside(const fs::path& child,const fs::path& parent){
 const auto relative=child.lexically_relative(parent);
 return !relative.empty()&&!relative.is_absolute()&&*relative.begin()!="..";
}
bool no_symlinks(const fs::path& root,const fs::path& target,std::string& error){
 const auto relative=target.lexically_relative(root);
 if(relative.empty()||relative.is_absolute()||*relative.begin()==".."){
  error="Model output path escapes the game directory";return false;
 }
 fs::path current=root;std::error_code ec;
 for(const auto& part:relative){
  if(part=="."||part.empty())continue;
  current/=part;
  const auto status=fs::symlink_status(current,ec);
  if(ec){
   if(ec==std::errc::no_such_file_or_directory){ec.clear();continue;}
   error="Cannot inspect output path: "+ec.message();return false;
  }
  if(fs::is_symlink(status)){error="Model output path contains a symbolic link";return false;}
 }
 return true;
}

bool parse_model_path(const fs::path& qc,std::string& model_name,std::string& error){
 std::error_code ec;const auto size=fs::file_size(qc,ec);
 if(ec||size==0||size>kMaxQcBytes){error="QC file is empty, unreadable or exceeds 1 MiB";return false;}
 std::ifstream input(qc);if(!input){error="Cannot open QC file";return false;}
 input.imbue(std::locale::classic());
 std::string line;bool found=false;
 while(std::getline(input,line)){
  if(line.size()>kMaxQcLine){error="QC line exceeds 64 KiB";return false;}
  const auto start=line.find_first_not_of(" \t\r");
  if(start==std::string::npos||line.compare(start,2,"//")==0)continue;
  std::istringstream row(line.substr(start));row.imbue(std::locale::classic());
  std::string directive;if(!(row>>directive)||lower(directive)!="$modelname")continue;
  if(found){error="QC declares $modelname more than once";return false;}
  std::string path;
  if(!(row>>std::quoted(path))||path.empty()){
   error="QC $modelname must use one quoted relative path";return false;
  }
  std::string extra;
  if(row>>extra&&extra.rfind("//",0)!=0){error="QC $modelname has extra fields";return false;}
  model_name=std::move(path);found=true;
 }
 if(input.bad()){error="I/O error while reading QC";return false;}
 if(!found){error="QC has no $modelname directive";return false;}
 return true;
}

bool resolve_model_output(const fs::path& qc,const fs::path& game,
                          fs::path& mdl,std::string& error){
 std::string name;if(!parse_model_path(qc,name,error))return false;
 if(name.find('\\')!=std::string::npos||name.find(':')!=std::string::npos||
    name.find('?')!=std::string::npos||name.find('#')!=std::string::npos){
  error="QC model path must use safe relative forward-slash syntax";return false;
 }
 const fs::path relative(name);
 if(relative.empty()||relative.is_absolute()||relative.has_root_name()||
    relative.has_root_directory()||lower(relative.extension().string())!=".mdl"){
  error="QC $modelname must be a relative .mdl path";return false;
 }
 for(const auto& part:relative)if(part.empty()||part=="."||part==".."){
  error="QC $modelname contains an unsafe path component";return false;
 }
 auto first=relative.begin();
 if(first==relative.end()||lower(first->string())!="models"){
  error="QC $modelname must be located below models/";return false;
 }
 mdl=(game/relative).lexically_normal();
 if(!inside(mdl,game)||mdl==game){error="QC model output escapes game directory";return false;}
 if(!no_symlinks(game,mdl.parent_path(),error))return false;
 std::error_code ec;fs::create_directories(mdl.parent_path(),ec);
 if(ec){error="Cannot create model output directory: "+ec.message();return false;}
 const fs::path canonical_parent=fs::canonical(mdl.parent_path(),ec);
 if(ec||!inside(canonical_parent,game)){
  error="Model output directory resolves outside game folder";return false;
 }
 if(!no_symlinks(game,canonical_parent,error))return false;
 fs::path vvd_candidate=mdl;vvd_candidate.replace_extension(".vvd");
 for(const auto& candidate:{mdl,vvd_candidate,
     mdl.parent_path()/(mdl.stem().string()+".dx90.vtx"),
     mdl.parent_path()/(mdl.stem().string()+".dx80.vtx"),
     mdl.parent_path()/(mdl.stem().string()+".sw.vtx"),
     mdl.parent_path()/(mdl.stem().string()+".xbox.vtx")}){
  const auto status=fs::symlink_status(candidate,ec);
  if(!ec&&fs::is_symlink(status)){error="Compiler output destination is a symbolic link";return false;}
  ec.clear();
 }
 return true;
}

bool nonempty_file(const fs::path& file,std::string& error){
 std::error_code ec;const auto status=fs::symlink_status(file,ec);
 if(ec||fs::is_symlink(status)||!fs::is_regular_file(status)){
  error="Required compiler output is missing or not a regular file: "+file.string();return false;
 }
 const auto size=fs::file_size(file,ec);
 if(ec||size==0){error="Required compiler output is empty: "+file.string();return false;}
 return true;
}
bool verify_outputs(const fs::path& mdl,std::vector<fs::path>& outputs,std::string& error){
 fs::path vvd=mdl;vvd.replace_extension(".vvd");
 if(!nonempty_file(mdl,error)||!nonempty_file(vvd,error))return false;
 outputs={mdl,vvd};
 const std::array<const char*,4> suffixes={".dx90.vtx",".dx80.vtx",".sw.vtx",".xbox.vtx"};
 const std::string stem=lower(mdl.stem().string());
 for(const char* suffix:suffixes){
  const fs::path candidate=mdl.parent_path()/(stem+suffix);
  std::error_code ec;const auto status=fs::symlink_status(candidate,ec);
  if(ec||fs::is_symlink(status)||!fs::is_regular_file(status))continue;
  const auto size=fs::file_size(candidate,ec);
  if(!ec&&size>0)outputs.push_back(candidate);
 }
 if(outputs.size()<3){error="studiomdl did not produce a non-empty VTX companion";return false;}
 return true;
}

#if defined(_WIN32)
std::wstring quote_arg(const std::wstring& value){
 std::wstring result=L"\"";std::size_t slashes=0;
 for(wchar_t ch:value){
  if(ch==L'\\')++slashes;
  else if(ch==L'"'){result.append(slashes*2+1,L'\\');result.push_back(L'"');slashes=0;}
  else{result.append(slashes,L'\\');slashes=0;result.push_back(ch);}
 }
 result.append(slashes*2,L'\\');result.push_back(L'"');return result;
}
bool run_process(const fs::path& exe,const fs::path& game,const fs::path& qc,
 const fs::path& log,std::uint32_t timeout,int& exit_code,bool& timed_out,std::string& error){
 SECURITY_ATTRIBUTES security{};security.nLength=sizeof(security);security.bInheritHandle=TRUE;
 HANDLE output=CreateFileW(log.c_str(),GENERIC_WRITE,FILE_SHARE_READ,&security,
  CREATE_ALWAYS,FILE_ATTRIBUTE_NORMAL,nullptr);
 if(output==INVALID_HANDLE_VALUE){error="Cannot create compiler log; Windows error "+std::to_string(GetLastError());return false;}
 HANDLE input=CreateFileW(L"NUL",GENERIC_READ,FILE_SHARE_READ|FILE_SHARE_WRITE,&security,
  OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);
 if(input==INVALID_HANDLE_VALUE){
  error="Cannot open NUL input handle; Windows error "+std::to_string(GetLastError());
  CloseHandle(output);
  return false;
 }
 const std::wstring exe_arg=exe.wstring(),game_arg=game.wstring(),qc_arg=qc.wstring();
 const std::wstring command=quote_arg(exe_arg)+L" -game "+quote_arg(game_arg)+L" "+quote_arg(qc_arg);
 std::vector<wchar_t> command_line(command.begin(),command.end());command_line.push_back(L'\0');
 STARTUPINFOW startup{};startup.cb=sizeof(startup);startup.dwFlags=STARTF_USESTDHANDLES|STARTF_USESHOWWINDOW;
 startup.wShowWindow=SW_HIDE;startup.hStdInput=input;
 startup.hStdOutput=output;startup.hStdError=output;
 PROCESS_INFORMATION process{};
 const BOOL created=CreateProcessW(exe.c_str(),command_line.data(),nullptr,nullptr,TRUE,
  CREATE_NO_WINDOW,nullptr,game.c_str(),&startup,&process);
 CloseHandle(output);
 CloseHandle(input);
 if(!created){error="CreateProcessW failed; Windows error "+std::to_string(GetLastError());return false;}
 const DWORD wait=WaitForSingleObject(process.hProcess,timeout);
 if(wait==WAIT_TIMEOUT){timed_out=true;TerminateProcess(process.hProcess,124);WaitForSingleObject(process.hProcess,INFINITE);exit_code=124;}
 else if(wait!=WAIT_OBJECT_0){
  error="WaitForSingleObject failed; Windows error "+std::to_string(GetLastError());
  TerminateProcess(process.hProcess,125);WaitForSingleObject(process.hProcess,INFINITE);
  CloseHandle(process.hThread);CloseHandle(process.hProcess);return false;
 }else{
  DWORD code=1;if(!GetExitCodeProcess(process.hProcess,&code)){
   error="GetExitCodeProcess failed; Windows error "+std::to_string(GetLastError());
   CloseHandle(process.hThread);CloseHandle(process.hProcess);return false;
  }
  exit_code=static_cast<int>(code);
 }
 CloseHandle(process.hThread);CloseHandle(process.hProcess);return true;
}
#else
bool run_process(const fs::path& exe,const fs::path& game,const fs::path& qc,
 const fs::path& log,std::uint32_t timeout,int& exit_code,bool& timed_out,std::string& error){
 if(::access(exe.c_str(),X_OK)!=0){error="Compiler executable is not executable";return false;}
 const std::string exe_arg=exe.string(),game_arg=game.string(),qc_arg=qc.string();
 char* const argv[]={const_cast<char*>(exe_arg.c_str()),const_cast<char*>("-game"),
  const_cast<char*>(game_arg.c_str()),const_cast<char*>(qc_arg.c_str()),nullptr};
 const int output=::open(log.c_str(),O_WRONLY|O_CREAT|O_TRUNC,0600);
 if(output<0){error="Cannot create compiler log: "+std::string(std::strerror(errno));return false;}
 const pid_t child=::fork();
 if(child<0){error="fork failed: "+std::string(std::strerror(errno));::close(output);return false;}
 if(child==0){
  if(::dup2(output,STDOUT_FILENO)<0||::dup2(output,STDERR_FILENO)<0)::_exit(126);
  ::close(output);if(::chdir(game_arg.c_str())!=0)::_exit(126);
  ::execv(exe_arg.c_str(),argv);::_exit(errno==ENOENT?127:126);
 }
 ::close(output);
 const auto deadline=std::chrono::steady_clock::now()+std::chrono::milliseconds(timeout);
 int status=0;
 while(true){
  const pid_t result=::waitpid(child,&status,WNOHANG);
  if(result==child)break;
  if(result<0&&errno!=EINTR){
   error="waitpid failed: "+std::string(std::strerror(errno));::kill(child,SIGKILL);
   while(::waitpid(child,&status,0)<0&&errno==EINTR){}return false;
  }
  if(std::chrono::steady_clock::now()>=deadline){
   timed_out=true;::kill(child,SIGKILL);while(::waitpid(child,&status,0)<0&&errno==EINTR){}
   exit_code=124;return true;
  }
  std::this_thread::sleep_for(std::chrono::milliseconds(20));
 }
 if(WIFEXITED(status))exit_code=WEXITSTATUS(status);
 else if(WIFSIGNALED(status))exit_code=128+WTERMSIG(status);
 else exit_code=125;
 return true;
}
#endif
}

CompileReport compile_with_studiomdl(const fs::path& compiler_path,const fs::path& game_path,
 const fs::path& qc_path,const fs::path& log_path,std::uint32_t timeout_ms){
 CompileReport report;
 try{
  std::error_code ec;
  for(const auto& item:{std::pair<fs::path,const char*>{compiler_path,"compiler executable"},
                        {game_path,"game directory"},{qc_path,"QC file"}}){
   const auto status=fs::symlink_status(item.first,ec);
   if(ec||status.type()==fs::file_type::not_found){
    report.message=std::string("The ")+item.second+" does not exist";report.status=CompileStatus::InvalidInput;return report;
   }
   if(fs::is_symlink(status)){
    report.message=std::string("The ")+item.second+" is a symbolic link";report.status=CompileStatus::InvalidInput;return report;
   }
   ec.clear();
  }
  const fs::path compiler=fs::canonical(compiler_path,ec);
  if(ec||!fs::is_regular_file(compiler)){report.message="Compiler must be a regular executable file";report.status=CompileStatus::InvalidInput;return report;}
  const fs::path game=fs::canonical(game_path,ec);
  if(ec||!fs::is_directory(game)){report.message="Game path must be a directory";report.status=CompileStatus::InvalidInput;return report;}
  const fs::path qc=fs::canonical(qc_path,ec);
  if(ec||!fs::is_regular_file(qc)){report.message="QC path must be a regular file";report.status=CompileStatus::InvalidInput;return report;}
  const fs::path game_info=game/"gameinfo.txt";
  const auto game_info_status=fs::symlink_status(game_info,ec);
  if(ec||fs::is_symlink(game_info_status)||!fs::is_regular_file(game_info_status)){
   report.message="Game directory must contain a regular non-symlink gameinfo.txt";report.status=CompileStatus::InvalidInput;return report;
  }

  const fs::path log=fs::absolute(log_path).lexically_normal();
  if(log.empty()||log==compiler||log==game||log==qc){
   report.message="Log path conflicts with an input";report.status=CompileStatus::InvalidInput;return report;
  }
  const auto log_status=fs::symlink_status(log,ec);
  if(!ec&&fs::is_symlink(log_status)){report.message="Log destination cannot be a symlink";report.status=CompileStatus::InvalidInput;return report;}
  ec.clear();
  if(!log.parent_path().empty()){
   fs::create_directories(log.parent_path(),ec);
   if(ec){report.message="Cannot create log directory: "+ec.message();report.status=CompileStatus::IoError;return report;}
  }

  if(timeout_ms==0)timeout_ms=kDefaultTimeout;
  timeout_ms=std::min(timeout_ms,kMaxTimeout);
  fs::path mdl;
  if(!resolve_model_output(qc,game,mdl,report.message)){report.status=CompileStatus::InvalidInput;return report;}
  fs::path vvd=mdl;vvd.replace_extension(".vvd");
  if(log==mdl||log==vvd||
     log==mdl.parent_path()/(mdl.stem().string()+".dx90.vtx")||
     log==mdl.parent_path()/(mdl.stem().string()+".dx80.vtx")||
     log==mdl.parent_path()/(mdl.stem().string()+".sw.vtx")||
     log==mdl.parent_path()/(mdl.stem().string()+".xbox.vtx")){
   report.message="Compiler log path conflicts with a model output";report.status=CompileStatus::InvalidInput;return report;
  }
  report.model_file=mdl;report.log_file=log;
  if(!run_process(compiler,game,qc,log,timeout_ms,report.exit_code,report.timed_out,report.message)){
   report.status=CompileStatus::LaunchError;return report;
  }
  if(report.timed_out){report.status=CompileStatus::TimedOut;report.message="studiomdl timed out";return report;}
  if(report.exit_code!=0){
   report.status=CompileStatus::CompilerFailed;
   report.message="studiomdl exited with code "+std::to_string(report.exit_code);return report;
  }
  if(!verify_outputs(mdl,report.outputs,report.message)){
   report.status=CompileStatus::MissingOutput;return report;
  }
  report.status=CompileStatus::Success;report.success=true;
  report.message="studiomdl completed and MDL/VVD/VTX outputs were verified";
  return report;
 }catch(const fs::filesystem_error& e){report.status=CompileStatus::IoError;report.message=e.what();}
  catch(const std::exception& e){report.status=CompileStatus::IoError;report.message=e.what();}
  catch(...){report.status=CompileStatus::IoError;report.message="Unknown Source compiler error";}
 return report;
}
} // namespace kirin::source
