#include "kirin/smd_retargeter.hpp"
#include <iostream>
#include <string>
int main(int argc,char** argv){
 if(argc!=6){std::cerr<<"Usage: kirin_retarget_smd <source.smd> <target-rig.smd> <mapping.txt> <output-dir> <model-name>\n";return 2;}
 std::string error;
 const auto result=kirin::source::retarget_smd_file(argv[1],argv[2],argv[3],argv[4],argv[5],error);
 if(result!=kirin::source::RetargetStatus::Success){
  std::cerr<<"Retarget failed: "<<error<<'\n';return result==kirin::source::RetargetStatus::IoError?3:1;
 }
 std::cout<<"Retargeted SMD/QC exported and validated.\n";return 0;
}
