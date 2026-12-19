#include "kirin/c_api.h"
#include "kirin/smd_retargeter.hpp"
#include "kirin/smd_validator.hpp"
#include <filesystem>
#include <fstream>
#include <iterator>
#include <iostream>
#include <string>
namespace fs=std::filesystem;
bool write_text(const fs::path& p,const std::string& text){
 fs::create_directories(p.parent_path());std::ofstream o(p,std::ios::binary);
 o.write(text.data(),static_cast<std::streamsize>(text.size()));return !!o;
}
int main(){
 const fs::path root=fs::temp_directory_path()/"kirin_smd_retarget_test";
 std::error_code ec;fs::remove_all(root,ec);fs::create_directories(root,ec);if(ec)return 1;
 const fs::path source=root/"source.smd";
 const std::string source_text=
  "version 1\nnodes\n0 \"root_joint\" -1\nend\nskeleton\ntime 0\n0 0 0 0 0 0 0\nend\n"
  "triangles\nmaterial_body\n"
  "0 0 0 0 0 0 1 0 0 1 0 1.0\n"
  "0 1 0 0 0 0 1 1 0 1 0 1.0\n"
  "0 0 0 1 0 0 1 0 1 1 0 1.0\nend\n";
 if(!write_text(source,source_text))return 2;
 const fs::path target=root/"target_rig.smd";
 const std::string target_text=
  "version 1\nnodes\n0 \"target_root\" -1\n1 \"pelvis\" 0\nend\n"
  "skeleton\ntime 0\n0 0 0 0 0 0 0\n1 0 0 10 0 0 0\nend\ntriangles\nend\n";
 if(!write_text(target,target_text))return 3;
 const fs::path mapping=root/"bone-map.txt";
 if(!write_text(mapping,"# exact source to target map\nroot_joint=pelvis\n"))return 4;
 const fs::path output=root/"retargeted";std::string error;
 const auto status=kirin::source::retarget_smd_file(source,target,mapping,output,"retargeted_model",error);
 if(status!=kirin::source::RetargetStatus::Success){
  std::cerr<<"Retarget status "<<static_cast<int>(status)<<": "<<error<<'\n';return 5;
 }
 const fs::path result=output/"retargeted_model.smd";
 const auto report=kirin::source::validate_smd_file(result,true);
 if(!report.valid||report.bone_count!=2||report.triangle_count!=1){
  std::cerr<<"Output SMD invalid: "<<report.message<<" bones="<<report.bone_count
           <<" triangles="<<report.triangle_count<<'\n';return 6;
 }
 std::ifstream in(result,std::ios::binary);
 const std::string text((std::istreambuf_iterator<char>(in)),std::istreambuf_iterator<char>());
 if(text.find("1 0.000000 0.000000 10.000000")==std::string::npos){
  std::cerr<<"First transformed vertex not found in output SMD\n"<<text;return 7;
 }
 if(text.find("1 1.000000 0.000000 10.000000")==std::string::npos){
  std::cerr<<"Second transformed vertex not found in output SMD\n"<<text;return 8;
 }
 if(!fs::exists(output/"retargeted_model.qc"))return 9;
 const fs::path bad=root/"bad-map.txt";
 if(!write_text(bad,"# no rows\n"))return 10;
 const auto bad_status=kirin::source::retarget_smd_file(source,target,bad,root/"bad","bad_model",error);
 if(bad_status!=kirin::source::RetargetStatus::InvalidMapping){
  std::cerr<<"Bad mapping was not rejected: "<<static_cast<int>(bad_status)<<" "<<error<<'\n';return 11;
 }
 const fs::path apiout=root/"api-output";char api_error[512]={};
 const auto api_status=kirin_retarget_source_smd(source.string().c_str(),target.string().c_str(),
  mapping.string().c_str(),apiout.string().c_str(),"api_retarget",api_error,sizeof(api_error));
 if(api_status!=KIRIN_STATUS_OK||!fs::exists(apiout/"api_retarget.smd")||
    !fs::exists(apiout/"api_retarget.qc")){
  std::cerr<<"C API retarget failed: "<<static_cast<int>(api_status)<<" "<<api_error<<'\n';return 12;
 }
 fs::remove_all(root,ec);return 0;
}
