#include "kirin/smd_retargeter.hpp"
#include "kirin/smd_validator.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <locale>
#include <map>
#include <sstream>
#include <string>
#include <system_error>
#include <unordered_map>
#include <vector>

namespace kirin::source {
namespace {
namespace fs=std::filesystem;
using V3=std::array<double,3>;
using M4=std::array<double,16>;
constexpr std::size_t kMaxLinks=8,kMaxTriangles=1000000,kMaxLine=64*1024;
constexpr std::uintmax_t kMaxMapBytes=128*1024;
struct Link{std::size_t bone;double weight;};
struct Vertex{std::size_t legacy=0;V3 p{},n{};double u=0,v=0;std::vector<Link> links;};
double& a(M4& m,std::size_t r,std::size_t c){return m[r*4+c];}
double a(const M4& m,std::size_t r,std::size_t c){return m[r*4+c];}
M4 identity(){M4 m{};a(m,0,0)=a(m,1,1)=a(m,2,2)=a(m,3,3)=1;return m;}
M4 multiply(const M4& x,const M4& y){
 M4 z{};for(std::size_t r=0;r<4;++r)for(std::size_t c=0;c<4;++c)
 for(std::size_t k=0;k<4;++k)a(z,r,c)+=a(x,r,k)*a(y,k,c);return z;
}
bool inverse(const M4& m,M4& o){
 const double x=a(m,0,0),y=a(m,0,1),z=a(m,0,2),p=a(m,1,0),q=a(m,1,1),r=a(m,1,2),
 s=a(m,2,0),t=a(m,2,1),u=a(m,2,2);
 const double d=x*(q*u-r*t)-y*(p*u-r*s)+z*(p*t-q*s);
 if(!std::isfinite(d)||std::fabs(d)<1e-12)return false;
 const double k=1.0/d;o=identity();
 a(o,0,0)=(q*u-r*t)*k;a(o,0,1)=(z*t-y*u)*k;a(o,0,2)=(y*r-z*q)*k;
 a(o,1,0)=(r*s-p*u)*k;a(o,1,1)=(x*u-z*s)*k;a(o,1,2)=(z*p-x*r)*k;
 a(o,2,0)=(p*t-q*s)*k;a(o,2,1)=(y*s-x*t)*k;a(o,2,2)=(x*q-y*p)*k;
 for(std::size_t i=0;i<3;++i)for(std::size_t j=0;j<3;++j)a(o,i,3)-=a(o,i,j)*a(m,j,3);
 return true;
}
bool normal_matrix(const M4& m,M4& o){
 M4 inv{};if(!inverse(m,inv))return false;o=identity();
 for(std::size_t r=0;r<3;++r)for(std::size_t c=0;c<3;++c)a(o,r,c)=a(inv,c,r);
 return true;
}
M4 bone_matrix(const SmdBone& b){
 const double x=b.rotation[0],y=b.rotation[1],z=b.rotation[2];
 const double cx=cos(x),sx=sin(x),cy=cos(y),sy=sin(y),cz=cos(z),sz=sin(z);
 M4 rx=identity(),ry=identity(),rz=identity();
 a(rx,1,1)=cx;a(rx,1,2)=-sx;a(rx,2,1)=sx;a(rx,2,2)=cx;
 a(ry,0,0)=cy;a(ry,0,2)=sy;a(ry,2,0)=-sy;a(ry,2,2)=cy;
 a(rz,0,0)=cz;a(rz,0,1)=-sz;a(rz,1,0)=sz;a(rz,1,1)=cz;
 M4 out=multiply(multiply(rz,ry),rx);
 for(std::size_t i=0;i<3;++i)a(out,i,3)=b.translation[i];
 return out;
}
bool worlds(const std::vector<SmdBone>& bones,std::vector<M4>& out,std::string& error){
 out.assign(bones.size(),identity());std::vector<unsigned char> state(bones.size(),0);
 const auto visit=[&](const auto& self,std::size_t id)->bool{
  if(state[id]==2)return true;if(state[id]==1){error="Bone hierarchy cycle";return false;}
  state[id]=1;const M4 local=bone_matrix(bones[id]);const int parent=bones[id].parent;
  if(parent>=0){if(parent>=static_cast<int>(bones.size())||!self(self,static_cast<std::size_t>(parent)))return false;
   out[id]=multiply(out[static_cast<std::size_t>(parent)],local);}else out[id]=local;
  state[id]=2;return true;
 };
 for(std::size_t i=0;i<bones.size();++i)if(!visit(visit,i))return false;return true;
}
V3 point(const M4& m,const V3& p){
 V3 out{};for(std::size_t r=0;r<3;++r){out[r]=a(m,r,3);for(std::size_t c=0;c<3;++c)out[r]+=a(m,r,c)*p[c];}return out;
}
V3 vector(const M4& m,const V3& p){
 V3 out{};for(std::size_t r=0;r<3;++r)for(std::size_t c=0;c<3;++c)out[r]+=a(m,r,c)*p[c];return out;
}
V3 cross(const V3& x,const V3& y){return {x[1]*y[2]-x[2]*y[1],x[2]*y[0]-x[0]*y[2],x[0]*y[1]-x[1]*y[0]};}
bool normalize(V3& v){
 const double d=v[0]*v[0]+v[1]*v[1]+v[2]*v[2];if(!std::isfinite(d)||d<1e-20)return false;
 const double k=1.0/std::sqrt(d);for(double& x:v)x*=k;return true;
}
std::string trim(std::string s){
 const auto first=s.find_first_not_of(" \t\r\n");if(first==std::string::npos)return {};
 const auto last=s.find_last_not_of(" \t\r\n");return s.substr(first,last-first+1);
}
bool valid_stem(const std::string& s){
 if(s.empty()||s.size()>48)return false;
 for(unsigned char c:s)if(!((c>='a'&&c<='z')||(c>='0'&&c<='9')||c=='_'||c=='-'))return false;
 return true;
}
bool make_mapping(const fs::path& file,const SmdValidationReport& src,const SmdValidationReport& dst,
 std::vector<std::size_t>& result,std::string& error){
 std::error_code ec;const auto st=fs::symlink_status(file,ec);
 if(ec||fs::is_symlink(st)||!fs::is_regular_file(st)){error="Mapping file must be a regular non-symlink file";return false;}
 const auto size=fs::file_size(file,ec);if(ec||size==0||size>kMaxMapBytes){error="Mapping file is empty or exceeds 128 KiB";return false;}
 std::unordered_map<std::string,std::size_t> si,di;
 for(std::size_t i=0;i<src.bones.size();++i)if(!si.emplace(src.bones[i].name,i).second){error="Duplicate source bone names are ambiguous";return false;}
 for(std::size_t i=0;i<dst.bones.size();++i)if(!di.emplace(dst.bones[i].name,i).second){error="Duplicate target bone names are ambiguous";return false;}
 std::ifstream in(file);if(!in){error="Cannot open mapping file";return false;}
 std::unordered_map<std::string,std::string> rows;std::string line;
 while(std::getline(in,line)){
  if(line.size()>2048){error="Mapping line exceeds 2 KiB";return false;}
  line=trim(std::move(line));if(line.empty()||line.front()=='#')continue;
  const auto pos=line.find('=');
  if(pos==std::string::npos||line.find('=',pos+1)!=std::string::npos){error="Expected source_bone=target_bone";return false;}
  const std::string from=trim(line.substr(0,pos)),to=trim(line.substr(pos+1));
  if(from.empty()||to.empty()||!rows.emplace(from,to).second){error="Empty or duplicate mapping row";return false;}
 }
 if(in.bad()){error="I/O error reading mapping file";return false;}
 result.resize(src.bones.size());
 for(std::size_t i=0;i<src.bones.size();++i){
  auto row=rows.find(src.bones[i].name);if(row==rows.end()){error="Missing mapping for source bone: "+src.bones[i].name;return false;}
  auto target=di.find(row->second);if(target==di.end()){error="Unknown target bone: "+row->second;return false;}
  result[i]=target->second;
 }
 for(const auto& row:rows)if(si.find(row.first)==si.end()){error="Unknown source bone in mapping: "+row.first;return false;}
 return true;
}
bool next_line(std::ifstream& in,std::string& line,std::string& error){
 while(std::getline(in,line)){
  if(line.size()>kMaxLine){error="SMD line exceeds 64 KiB";return false;}
  if(!line.empty()&&line.back()=='\r')line.pop_back();
  if(line.find_first_not_of(" \t")!=std::string::npos)return true;
 }
 error="Unexpected end of SMD";return false;
}
bool seek_triangles(std::ifstream& in,std::size_t bones,std::string& error){
 std::string line;
 if(!next_line(in,line,error)||line!="version 1"||!next_line(in,line,error)||line!="nodes"){
  error="Source SMD header changed after validation";return false;
 }
 while(next_line(in,line,error))if(line=="end")break;
 if(!in||!next_line(in,line,error)||line!="skeleton"||!next_line(in,line,error)||line!="time 0"){
  error="Source SMD skeleton header is invalid";return false;
 }
 for(std::size_t i=0;i<bones;++i)if(!next_line(in,line,error)){error="Source SMD pose truncated";return false;}
 if(!next_line(in,line,error)||line!="end"||!next_line(in,line,error)||line!="triangles"){
  error="Source SMD triangles section missing";return false;
 }
 return true;
}
bool parse_vertex(const std::string& line,std::size_t bones,Vertex& v,std::string& error){
 std::istringstream row(line);row.imbue(std::locale::classic());std::size_t count=0;
 if(!(row>>v.legacy>>v.p[0]>>v.p[1]>>v.p[2]>>v.n[0]>>v.n[1]>>v.n[2]>>v.u>>v.v>>count)){
  error="Malformed source vertex";return false;
 }
 if(v.legacy>=bones||count>kMaxLinks){error="Invalid source vertex bone or link count";return false;}
 for(double x:v.p)if(!std::isfinite(x)){error="Non-finite source vertex position";return false;}
 for(double x:v.n)if(!std::isfinite(x)){error="Non-finite source vertex normal";return false;}
 if(!std::isfinite(v.u)||!std::isfinite(v.v)){error="Non-finite source UV";return false;}
 if(count==0)v.links.push_back({v.legacy,1.0});
 else{
  double sum=0;
  for(std::size_t i=0;i<count;++i){
   std::size_t bone=0;double weight=0;
   if(!(row>>bone>>weight)||bone>=bones||!std::isfinite(weight)||weight<=0){error="Invalid vertex weight link";return false;}
   v.links.push_back({bone,weight});sum+=weight;
  }
  if(!std::isfinite(sum)||std::fabs(sum-1.0)>0.01){error="Vertex weights are not normalized";return false;}
 }
 std::string extra;if(row>>extra){error="Unexpected source vertex fields";return false;}return true;
}
bool write_qc(const fs::path& staging_path,const std::string& name,std::string& error){
 std::ofstream out(staging_path,std::ios::binary|std::ios::trunc);
 if(!out){error="Cannot open retarget QC staging file";return false;}
 out.imbue(std::locale::classic());
 out<<"$modelname \"models/kirin/"<<name<<".mdl\"\n"
    <<"$body \"body\" \""<<name<<".smd\"\n"
    <<"$surfaceprop \"flesh\"\n$cdmaterials \"models/kirin\"\n"
    <<"$sequence \"idle\" \""<<name<<".smd\" fps 30\n";
 out.flush();
 if(!out){out.close();std::error_code ignored;fs::remove(staging_path,ignored);error="Retarget QC write failed";return false;}
 out.close();
 if(!out){std::error_code ignored;fs::remove(staging_path,ignored);error="Retarget QC close failed";return false;}
 return true;
}
class StagingFileCleanup {
public:
 explicit StagingFileCleanup(std::vector<fs::path> paths)
     : paths_(std::move(paths)) {}
 StagingFileCleanup(const StagingFileCleanup&)=delete;
 StagingFileCleanup& operator=(const StagingFileCleanup&)=delete;
 ~StagingFileCleanup() noexcept {
  std::error_code ignored;
  for(const auto& path:paths_)fs::remove(path,ignored);
 }
private:
 std::vector<fs::path> paths_;
};

bool install(const fs::path& tmp,const fs::path& dest,std::string& error){
 std::error_code ec;const auto st=fs::symlink_status(dest,ec);
 if(!ec&&fs::is_symlink(st)){error="Output path is a symlink";return false;}
 ec.clear();fs::rename(tmp,dest,ec);
 if(ec){ec.clear();fs::remove(dest,ec);ec.clear();fs::rename(tmp,dest,ec);}
 if(ec){error="Cannot install output file: "+dest.string();return false;}return true;
}
}

RetargetStatus retarget_smd_file(const fs::path& source_path,const fs::path& target_path,
 const fs::path& mapping_path,const fs::path& output_directory,const std::string& model_name,
 std::string& error){
 error.clear();
 if(!valid_stem(model_name)){error="Invalid model name; use 1-48 lowercase letters, digits, _ or -";return RetargetStatus::Unsupported;}
 const auto source=validate_smd_file(source_path,true);
 if(!source.valid){error="Source SMD invalid: "+source.message;return RetargetStatus::InvalidInput;}
 const auto target=validate_smd_file(target_path,false);
 if(!target.valid){error="Target rig SMD invalid: "+target.message;return RetargetStatus::InvalidInput;}
 if(target.bones.empty()||target.bones.size()>128){error="Target rig must contain 1-128 bones";return RetargetStatus::Unsupported;}
 std::vector<std::size_t> map;
 if(!make_mapping(mapping_path,source,target,map,error))return RetargetStatus::InvalidMapping;
 std::vector<M4> src_world,dst_world;
 if(!worlds(source.bones,src_world,error)||!worlds(target.bones,dst_world,error))return RetargetStatus::InvalidInput;
 std::vector<M4> transforms(source.bones.size()),normal_transforms(source.bones.size());
 for(std::size_t i=0;i<source.bones.size();++i){
  M4 inv{};if(!inverse(src_world[i],inv)){error="Source reference bone matrix is singular";return RetargetStatus::InvalidInput;}
  transforms[i]=multiply(dst_world[map[i]],inv);
  if(!normal_matrix(transforms[i],normal_transforms[i])){error="Retarget normal matrix is singular";return RetargetStatus::InvalidInput;}
 }
 try{
  std::error_code ec;const auto dir_status=fs::symlink_status(output_directory,ec);
  if(!ec&&fs::is_symlink(dir_status)){error="Output directory cannot be a symlink";return RetargetStatus::IoError;}
  ec.clear();fs::create_directories(output_directory,ec);
  if(ec||!fs::is_directory(output_directory)){error="Cannot create output directory";return RetargetStatus::IoError;}
  const fs::path output_root=fs::canonical(output_directory,ec);
  if(ec||!fs::is_directory(output_root)){error="Cannot resolve retarget output directory";return RetargetStatus::IoError;}
  const fs::path src_real=fs::canonical(source_path,ec);if(ec){error="Cannot resolve source file";return RetargetStatus::IoError;}
  const fs::path dst_real=fs::canonical(target_path,ec);if(ec){error="Cannot resolve target rig";return RetargetStatus::IoError;}
  const fs::path map_real=fs::canonical(mapping_path,ec);if(ec){error="Cannot resolve mapping file";return RetargetStatus::IoError;}
  const fs::path smd=output_root/(model_name+".smd"),qc=output_root/(model_name+".qc");
  const fs::path smd_tmp(smd.string()+".tmp"),qc_tmp(qc.string()+".tmp");
  const std::array<fs::path,4> output_paths={smd,qc,smd_tmp,qc_tmp};
  for(const auto& output_path:output_paths){
   const fs::path normalized=fs::absolute(output_path).lexically_normal();
   if(normalized==src_real||normalized==dst_real||normalized==map_real){
    error="Output or staging path cannot overwrite source, target rig or mapping input";
    return RetargetStatus::IoError;
   }
  }
  for(const auto& p:output_paths){
   const auto st=fs::symlink_status(p,ec);
   if(!ec&&fs::is_symlink(st)){error="Output path cannot be a symlink";return RetargetStatus::IoError;}
   ec.clear();
  }
  std::ifstream in(source_path,std::ios::binary);if(!in){error="Cannot reopen source SMD";return RetargetStatus::IoError;}
  if(!seek_triangles(in,source.bones.size(),error))return RetargetStatus::InvalidInput;
  StagingFileCleanup staging_cleanup({smd_tmp,qc_tmp});
  std::ofstream out(smd_tmp,std::ios::binary|std::ios::trunc);if(!out){error="Cannot open temporary retarget SMD";return RetargetStatus::IoError;}
  out.imbue(std::locale::classic());out<<std::fixed<<std::setprecision(6);
  out<<"version 1\nnodes\n";
  for(const auto& b:target.bones)out<<b.id<<' '<<std::quoted(b.name)<<' '<<b.parent<<'\n';
  out<<"end\nskeleton\ntime 0\n";
  for(const auto& b:target.bones)out<<b.id<<' '<<b.translation[0]<<' '<<b.translation[1]<<' '
    <<b.translation[2]<<' '<<b.rotation[0]<<' '<<b.rotation[1]<<' '<<b.rotation[2]<<'\n';
  out<<"end\ntriangles\n";
  std::string line;std::size_t triangle_count=0;
  while(next_line(in,line,error)){
   if(line=="end")break;
   if(line.size()>256){out.close();error="Material name exceeds 256 characters";return RetargetStatus::InvalidInput;}
   out<<line<<'\n';Vertex vertices[3];
   for(auto& v:vertices)if(!next_line(in,line,error)||!parse_vertex(line,source.bones.size(),v,error)){
    out.close();return RetargetStatus::InvalidInput;
   }
   V3 positions[3]{},normals[3]{};std::map<std::size_t,double> weights[3];
   for(std::size_t vi=0;vi<3;++vi){
    double total=0;
    for(const auto& link:vertices[vi].links){
     const V3 p=point(transforms[link.bone],vertices[vi].p);
     const V3 n=vector(normal_transforms[link.bone],vertices[vi].n);
     for(std::size_t axis=0;axis<3;++axis){positions[vi][axis]+=p[axis]*link.weight;normals[vi][axis]+=n[axis]*link.weight;}
     weights[vi][map[link.bone]]+=link.weight;total+=link.weight;
    }
    if(!std::isfinite(total)||total<=0||weights[vi].empty()||weights[vi].size()>kMaxLinks){
     out.close();error="Retargeted vertex has invalid weight links";return RetargetStatus::InvalidInput;
    }
    for(double& x:positions[vi])x/=total;
    for(double& x:normals[vi])x/=total;
    normalize(normals[vi]);
    for(auto& entry:weights[vi])entry.second/=total;
   }
   V3 e1{},e2{};for(std::size_t axis=0;axis<3;++axis){e1[axis]=positions[1][axis]-positions[0][axis];e2[axis]=positions[2][axis]-positions[0][axis];}
   V3 face=cross(e1,e2);if(!normalize(face)){out.close();error="Retarget produced a degenerate triangle";return RetargetStatus::InvalidInput;}
   for(std::size_t vi=0;vi<3;++vi){
    if(!normalize(normals[vi]))normals[vi]=face;
    std::size_t legacy=weights[vi].begin()->first;double max_weight=-1;
    for(const auto& entry:weights[vi])if(entry.second>max_weight){max_weight=entry.second;legacy=entry.first;}
    out<<legacy<<' '<<positions[vi][0]<<' '<<positions[vi][1]<<' '<<positions[vi][2]<<' '
       <<normals[vi][0]<<' '<<normals[vi][1]<<' '<<normals[vi][2]<<' '
       <<vertices[vi].u<<' '<<vertices[vi].v<<' '<<weights[vi].size();
    for(const auto& entry:weights[vi])out<<' '<<entry.first<<' '<<entry.second;
    out<<'\n';
   }
   if(!out){out.close();error="Retarget SMD write failed";return RetargetStatus::IoError;}
   if(++triangle_count>kMaxTriangles){out.close();error="Retarget exceeds one million triangles";return RetargetStatus::Unsupported;}
  }
  if(in.bad()){out.close();error="Source SMD read failed";return RetargetStatus::IoError;}
  if(triangle_count!=source.triangle_count){out.close();error="Source triangle count changed after validation";return RetargetStatus::InvalidInput;}
  out<<"end\n";out.flush();if(!out){out.close();error="Retarget SMD final write failed";return RetargetStatus::IoError;}
  out.close();if(!out){error="Retarget SMD close failed";return RetargetStatus::IoError;}
  const auto check=validate_smd_file(smd_tmp,true);
  if(!check.valid){fs::remove(smd_tmp,ec);error="Retarget output validation failed: "+check.message;return RetargetStatus::InvalidInput;}
  if(!write_qc(qc_tmp,model_name,error)){fs::remove(smd_tmp,ec);return RetargetStatus::IoError;}
  if(!install(smd_tmp,smd,error)){fs::remove(smd_tmp,ec);fs::remove(qc_tmp,ec);return RetargetStatus::IoError;}
  if(!install(qc_tmp,qc,error)){fs::remove(qc_tmp,ec);fs::remove(smd,ec);return RetargetStatus::IoError;}
  return RetargetStatus::Success;
 }catch(const fs::filesystem_error& e){error=e.what();return RetargetStatus::IoError;}
  catch(const std::exception& e){error=e.what();return RetargetStatus::IoError;}
  catch(...){error="Unknown SMD retargeting error";return RetargetStatus::IoError;}
}
} // namespace kirin::source
