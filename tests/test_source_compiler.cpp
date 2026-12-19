#include "kirin/c_api.h"
#include "kirin/source_compiler.hpp"
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <sstream>
#include <string>
namespace fs=std::filesystem;
bool write_text(const fs::path& p,const std::string& value){
 fs::create_directories(p.parent_path());std::ofstream out(p,std::ios::binary);
 out.write(value.data(),static_cast<std::streamsize>(value.size()));return !!out;
}
int main(int argc,char** argv){
 if(argc<1||argv==nullptr||argv[0]==nullptr)return 18;
#if defined(_WIN32)
 const fs::path fake_name="fake_studiomdl.exe";
#else
 const fs::path fake_name="fake_studiomdl";
#endif
 const fs::path compiler=fs::absolute(fs::path(argv[0])).parent_path()/fake_name;
 if(!fs::is_regular_file(compiler)){
  std::cerr<<"Fake compiler not found next to test binary: "<<compiler<<'\n';return 19;
 }
 const fs::path root=fs::temp_directory_path()/"kirin source compiler test";
 std::error_code ec;fs::remove_all(root,ec);fs::create_directories(root/"game",ec);if(ec)return 1;
 if(!write_text(root/"game"/"gameinfo.txt","GameInfo {}\n"))return 2;
 const fs::path qc=root/"valid.qc";
 if(!write_text(qc,"$modelname \"models/kirin/test.mdl\"\n"))return 3;
 const fs::path log=root/"logs"/"compiler.log";
 const auto good=kirin::source::compile_with_studiomdl(compiler,root/"game",qc,log,5000);
 if(!good.success||good.status!=kirin::source::CompileStatus::Success||
    good.exit_code!=0||good.outputs.size()!=3||!fs::exists(log)){
  std::cerr<<"Compile success case: status="<<static_cast<int>(good.status)
           <<" exit="<<good.exit_code<<" outputs="<<good.outputs.size()
           <<" message="<<good.message<<'\n';return 4;
 }
 std::ifstream log_input(log,std::ios::binary);
 const std::string log_text((std::istreambuf_iterator<char>(log_input)),std::istreambuf_iterator<char>());
 log_input.close();
 std::istringstream log_lines(log_text);
 std::string marker,game_argument,qc_argument;
 std::getline(log_lines,marker);
 std::getline(log_lines,marker);
 std::getline(log_lines,game_argument);
 std::getline(log_lines,qc_argument);
 if(!game_argument.empty()&&game_argument.back()=='\\r')game_argument.pop_back();
 if(!qc_argument.empty()&&qc_argument.back()=='\\r')qc_argument.pop_back();
 std::error_code equivalent_error;
 const bool game_matches=fs::equivalent(fs::path(game_argument),root/"game",equivalent_error);
 equivalent_error.clear();
 const bool qc_matches=fs::equivalent(fs::path(qc_argument),qc,equivalent_error);
 if(log_text.find("FAKE_STUDIOMDL")==std::string::npos||
    game_argument.empty()||qc_argument.empty()||!game_matches||!qc_matches){
  std::cerr<<"Compiler log argument mismatch:\n"<<log_text
           <<"\nExpected game: "<<(root/"game")
           <<"\nExpected QC: "<<qc<<'\\n';
  return 5;
 }
 const fs::path fail_qc=root/"fail.qc";
 if(!write_text(fail_qc,"$modelname \"models/kirin/fail.mdl\"\n"))return 6;
 const auto failed=kirin::source::compile_with_studiomdl(compiler,root/"game",fail_qc,root/"logs"/"failed.log",5000);
 if(failed.success||failed.status!=kirin::source::CompileStatus::CompilerFailed||failed.exit_code!=7){
  std::cerr<<"Failure propagation mismatch: status="<<static_cast<int>(failed.status)
           <<" exit="<<failed.exit_code<<" message="<<failed.message<<'\n';return 7;
 }
 const fs::path missing_qc=root/"no_output.qc";
 if(!write_text(missing_qc,"$modelname \"models/kirin/missing.mdl\"\n"))return 8;
 const auto missing=kirin::source::compile_with_studiomdl(compiler,root/"game",missing_qc,root/"logs"/"missing.log",5000);
 if(missing.success||missing.status!=kirin::source::CompileStatus::MissingOutput||missing.exit_code!=0){
  std::cerr<<"Missing output check mismatch: status="<<static_cast<int>(missing.status)
           <<" exit="<<missing.exit_code<<" message="<<missing.message<<'\n';return 9;
 }
 const fs::path slow_qc=root/"slow.qc";
 if(!write_text(slow_qc,"$modelname \"models/kirin/slow.mdl\"\n"))return 10;
 const auto timed=kirin::source::compile_with_studiomdl(compiler,root/"game",slow_qc,root/"logs"/"timeout.log",100);
 if(timed.success||timed.status!=kirin::source::CompileStatus::TimedOut||!timed.timed_out||timed.exit_code!=124){
  std::cerr<<"Timeout check mismatch: status="<<static_cast<int>(timed.status)
           <<" timed_out="<<timed.timed_out<<" exit="<<timed.exit_code<<'\n';return 11;
 }
 const fs::path unsafe_qc=root/"unsafe.qc";
 if(!write_text(unsafe_qc,"$modelname \"../outside.mdl\"\n"))return 12;
 const fs::path unsafe_log=root/"logs"/"unsafe.log";
 const auto unsafe=kirin::source::compile_with_studiomdl(compiler,root/"game",unsafe_qc,unsafe_log,5000);
 if(unsafe.success||unsafe.status!=kirin::source::CompileStatus::InvalidInput||
    fs::exists(unsafe_log)||fs::exists(root/"outside.mdl"))return 13;
 const fs::path api_qc=root/"api.qc";
 if(!write_text(api_qc,"$modelname \"models/kirin/api_model.mdl\"\n"))return 14;
 int exit_code=-1;char api_error[512]={};
 const auto api_status=kirin_compile_source_model(compiler.string().c_str(),
  (root/"game").string().c_str(),api_qc.string().c_str(),
  (root/"logs"/"api.log").string().c_str(),5000,&exit_code,api_error,sizeof(api_error));
 if(api_status!=KIRIN_STATUS_OK||exit_code!=0){
  std::cerr<<"C API compile failed: "<<static_cast<int>(api_status)<<" "<<api_error<<'\n';return 15;
 }
 fs::remove_all(root,ec);
 if(ec){std::cerr<<"Compiler test cleanup failed: "<<ec.message()<<'\n';return 16;}
 return 0;
}
