
// ================================================================================
// Verified source from @imguisource_bot
// Main chat/ch: @ImGui_Source_FIXNEY (ImGui Source)
// Reserve: @il2cpp_src (shit src 🧨)
// ================================================================================

#include "native_third_person.hpp"
#include "extra_readers.hpp"
#include "model_pose.hpp"
namespace native_third_person {namespace {
struct mode {uint64_t object=0,klass=0;int offset=0;uint8_t original=0;bool owned=false;};
struct snapshot {int pid=-1;uint64_t base=0,local=0,id=0,eml=0,driver=0,state=0,camera=0,native=0;int instance=0;Vector3 original{},written{};bool offset_owned=false;std::vector<mode> modes;};
snapshot saved;bool running=false;const char* message="Disabled";
bool same_driver(){return saved.pid==proc::pid&&saved.base==proc::lib&&model_pose::object_type(saved.driver,0,"kmc","")&&rpm<uint64_t>(saved.eml+0x50)==saved.driver&&rpm<uint64_t>(saved.driver+0x20)==saved.camera&&rpm<uint64_t>(saved.camera+0x10)==saved.native&&rpm<int>(saved.native+8)==saved.instance;}
bool same_owner(){return same_driver()&&rpm<uint64_t>(saved.local+v100::net_object_id)==saved.id&&rpm<uint64_t>(saved.eml+0x18)==saved.local;}
void dirty(){for(const auto& m:saved.modes)if(m.offset==0x62&&rpm<uint64_t>(m.object)==m.klass){uint8_t yes=1;mem_write(m.object+0x61,&yes,1);}}
void restore(){
 if(same_driver()){
  if(saved.offset_owned){Vector3 value{};if(mem_read(saved.driver+0x38,&value,sizeof(value))&&!std::memcmp(&value,&saved.written,sizeof(value)))mem_write(saved.driver+0x38,&saved.original,sizeof(saved.original));}
 }
 if(same_owner()){
  for(const auto& m:saved.modes)if(m.owned&&rpm<uint64_t>(m.object)==m.klass&&rpm<uint8_t>(m.object+m.offset)==0)mem_write(m.object+m.offset,&m.original,1);
  dirty();
 }saved={};running=false;
}
bool bind(uint64_t local){
 saved.pid=proc::pid;saved.base=proc::lib;saved.local=local;saved.id=rpm<uint64_t>(local+v100::net_object_id);saved.eml=extra_readers::component(local,"qkn");saved.driver=rpm<uint64_t>(saved.eml+0x50);saved.state=rpm<uint64_t>(saved.driver+0x10);saved.camera=rpm<uint64_t>(saved.driver+0x20);saved.native=rpm<uint64_t>(saved.camera+0x10);saved.instance=rpm<int>(saved.native+8);
 if(!saved.instance||!same_owner()||!model_pose::object_type(saved.state,0,"bor","")||!mem_read(saved.driver+0x38,&saved.original,sizeof(saved.original))||!projection_math::finite_position(saved.original)||Vector3::Magnitude(saved.original)>2)return false;
 saved.modes.push_back({local,rpm<uint64_t>(local),0x80,rpm<uint8_t>(local+0x80),false});
 for(auto item:std::vector<std::pair<const char*,int>>{{"chc",0xb8},{"xzl",0xb8},{"hpd",0x62},{"mex",0x78},{"hez",0xd9},{"nvn",0xa8}}){auto c=extra_readers::component(local,item.first);if(c){auto value=rpm<uint8_t>(c+item.second);if(value<=1)saved.modes.push_back({c,rpm<uint64_t>(c),item.second,value,false});}}
 return true;
}
}
void tick(bool enabled,float distance,float height,float shoulder,uint64_t local){
 if(!enabled||!local||!player::local(local)||player::health(local)<=0){restore();message=enabled?"Waiting for player":"Disabled";return;}
 if(!std::isfinite(distance)||!std::isfinite(height)||!std::isfinite(shoulder)){restore();message="Invalid settings";return;}
 if(saved.local!=local||!same_owner()){restore();if(!bind(local)){saved={};message="Finding camera";return;}}
 if(rpm<uint64_t>(saved.driver+0x10)!=saved.state){restore();message="Camera changed";return;}
 const Vector3 offset(std::clamp(shoulder,-1.f,1.f),std::clamp(height,-.2f,1.5f),-std::clamp(distance,1.f,5.f));bool changed=false;uint8_t zero=0;
 for(auto& m:saved.modes)if(rpm<uint64_t>(m.object)==m.klass){const auto current=rpm<uint8_t>(m.object+m.offset);if(current==1&&mem_write(m.object+m.offset,&zero,1)){m.owned=true;changed=true;}}
 if(changed)dirty();const bool wrote=mem_write(saved.driver+0x38,&offset,sizeof(offset));if(wrote){saved.written=offset;saved.offset_owned=true;}running=wrote;message=running?"Third person active":"Camera unavailable";
}
void pause(){restore();message="Disabled";}bool active(){return running;}uint64_t camera(){return running?saved.native:0;}const char* status(){return message;}
}
