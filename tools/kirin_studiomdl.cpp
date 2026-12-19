#include "kirin/source_compiler.hpp"
#include <cstdint>
#include <iostream>
#include <string>
int main(int argc,char** argv){
 if(argc!=5&&argc!=6){
  std::cerr<<"Usage: kirin_studiomdl <compiler> <game-dir> <model.qc> <log-file> [timeout-ms]\n";return 2;
 }
 std::uint32_t timeout=900000;
 if(argc==6){
  try{const auto value=std::stoul(argv[5]);if(value>900000UL){std::cerr<<"Timeout must be 0-900000 ms\n";return 2;}timeout=static_cast<std::uint32_t>(value);}
  catch(...){std::cerr<<"Invalid timeout\n";return 2;}
 }
 const auto result=kirin::source::compile_with_studiomdl(argv[1],argv[2],argv[3],argv[4],timeout);
 if(!result.success){
  std::cerr<<"studiomdl failed: "<<result.message<<"\nExit code: "<<result.exit_code<<"\nLog: "<<result.log_file<<'\n';
  if(result.status==kirin::source::CompileStatus::TimedOut)return 124;
  return result.exit_code>0?result.exit_code:1;
 }
 std::cout<<result.message<<"\nModel: "<<result.model_file<<"\nLog: "<<result.log_file<<"\n";
 for(const auto& output:result.outputs)std::cout<<output<<'\n';
 return 0;
}
