#include "kirin/model_inspector.hpp"
#include <iostream>
#include <string>
int main(int argc,char** argv) {
    if(argc!=4) {
        std::cerr<<"Usage: kirin_model_export <model.gltf|model.glb> <output-directory> <model-name>\n";
        return 2;
    }
    std::string error;
    const auto status=kirin::model::export_source_files(argv[1],argv[2],argv[3],error);
    if(status!=kirin::model::ExportStatus::Success) {
        std::cerr<<"Source export failed: "<<error<<'\n';
        return status==kirin::model::ExportStatus::IoError?3:1;
    }
    std::cout<<"Reference SMD and starter QC exported. studiomdl compilation is not performed.\n";
    return 0;
}
