#include <chrono>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <string>
#include <thread>
namespace fs=std::filesystem;
int main(int argc,char** argv){
 if(argc!=4||std::string(argv[1])!="-game")return 10;
 const fs::path game=argv[2],qc=argv[3];
 std::cout<<"FAKE_STUDIOMDL\n-game\n"<<game.string()<<'\n'<<qc.string()<<'\n';
 const std::string filename=qc.filename().string();
 if(filename=="fail.qc")return 7;
 if(filename=="no_output.qc")return 0;
 if(filename=="slow.qc")std::this_thread::sleep_for(std::chrono::seconds(2));
 std::ifstream input(qc);if(!input)return 11;
 std::string line,model;
 while(std::getline(input,line)){
  std::istringstream row(line);std::string directive;
  if(!(row>>directive)||directive!="$modelname")continue;
  if(!(row>>std::quoted(model)))return 12;
  break;
 }
 if(model.empty())return 13;
 const fs::path output=(game/fs::path(model)).lexically_normal();
 std::error_code ec;fs::create_directories(output.parent_path(),ec);if(ec)return 14;
 const auto write=[](const fs::path& p,const char* data){
  std::ofstream out(p,std::ios::binary);out<<data;return static_cast<bool>(out);
 };
 fs::path vvd=output;vvd.replace_extension(".vvd");
 const fs::path vtx=output.parent_path()/(output.stem().string()+".dx90.vtx");
 return write(output,"fake mdl")&&write(vvd,"fake vvd")&&write(vtx,"fake vtx")?0:15;
}
