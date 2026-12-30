
// ================================================================================
// [TG] @imguisource_bot -> @ImGui_Source_FIXNEY (ImGui Source) -> @il2cpp_src (shit src 🧨)
// ================================================================================

#pragma once
#include "player.hpp"
#include <map>
#include <array>
#include <deque>
#include <set>
#include <string>
namespace extra_readers {
inline uint64_t context_epoch=0;
inline constexpr uint64_t world_typeinfo=0xcd2f9b0,foc_typeinfo=0xcd30b70,weapon_typeinfo=0xcd30d00;
inline std::string type_name(uint64_t object) {
    if(!plausible(object)||(object&7))return {};
    const auto klass=rpm<uint64_t>(object);
    static int pid=-1;static uint64_t lib=0;static std::map<uint64_t,std::string> names;
    if(pid!=proc::pid||lib!=proc::lib){names.clear();pid=proc::pid;lib=proc::lib;}
    const auto cached=names.find(klass);if(cached!=names.end())return cached->second;
    const auto name=rpm<uint64_t>(klass+v100::class_name);
    char text[96]{};if(!plausible(klass)||!plausible(name)||!mem_read(name,text,sizeof(text)))return {};
    if(!std::memchr(text,0,sizeof(text)))return {};
    for(const auto* p=text;*p;++p)if(uint8_t(*p)<32||uint8_t(*p)>126)return {};
    if(names.size()>4096)names.clear();names[klass]=text;return text;
}
inline const char* weapon_label(uint8_t id) {
    switch(id) {
    case 11:return "G22";
    case 12:return "USP";
    case 13:return "P350";
    case 15:return "Deagle";
    case 16:return "Tec9";
    case 17:return "FiveSeven";
    case 18:return "Berettas";
    case 32:return "UMP45";
    case 33:return "AkimboUzi";
    case 34:return "MP7";
    case 35:return "P90";
    case 36:return "MP5";
    case 37:return "MAC10";
    case 42:return "VAL";
    case 43:return "M4A1";
    case 44:return "AKR";
    case 45:return "AKR12";
    case 46:return "M4";
    case 47:return "M16";
    case 48:return "FAMAS";
    case 49:return "FnFal";
    case 51:return "AWM";
    case 52:return "M40";
    case 53:return "M110";
    case 54:return "Mallard";
    case 62:return "SM1014";
    case 63:return "FabM";
    case 64:return "M60";
    case 65:return "SPAS";
    case 70:return "Knife";
    case 71:return "Hands";
    case 91:return "HE";
    case 92:return "Smoke";
    case 93:return "Flash";
    case 94:return "Molotov";
    case 95:return "Incendiary";
    case 100:return "C4";
    case 101:return "Defuser";
    case 102:return "DefuseKit";
    case 110:return "Vest";
    case 111:return "VestAndHelmet";
    default:return nullptr;
    }
}
struct list_header {uint64_t items;int32_t count,pad;};
inline bool references(uint64_t list,std::vector<uint64_t>& out,int limit=256) {
    out.clear();list_header a{},b{};
    if(!plausible(list)||!mem_read(list+0x10,&a,sizeof(a))||a.count<0||a.count>limit)return false;
    if(a.count==0)return true;
    if(!plausible(a.items)||rpm<uint64_t>(a.items+0x18)<uint64_t(a.count)||rpm<uint64_t>(a.items+0x18)>8192)return false;
    out.resize(a.count);std::vector<uint64_t> check(out.size());
    if(!mem_read(a.items+0x20,out.data(),out.size()*8)||!mem_read(a.items+0x20,check.data(),check.size()*8)||
       !mem_read(list+0x10,&b,sizeof(b))||a.items!=b.items||a.count!=b.count||out!=check){out.clear();return false;}
    return true;
}
inline uint64_t component(uint64_t object,const char* name) {
    const auto container=rpm<uint64_t>(object+0x20);if(!plausible(container))return 0;
    uint64_t arrays[6]{};if(!mem_read(container+0x10,arrays,sizeof(arrays)))return 0;
    for(auto array:arrays) {
        auto count=rpm<uint64_t>(array+0x18);if(!plausible(array)||count>256)continue;
        std::vector<uint64_t> entries(size_t(count),0);
        if(count&&!mem_read(array+0x20,entries.data(),entries.size()*8))continue;
        for(auto value:entries)if(type_name(value)==name)return value;
    }
    return 0;
}
inline int field_offset(uint64_t object,const char* name) {
    // Read live FieldInfo descriptors for fully shared generic classes; dump offsets are zero.
    const auto klass=rpm<uint64_t>(object);if(!plausible(klass))return -1;
    static std::map<std::pair<uint64_t,std::string>,int> cache;
    static int pid=-1;static uint64_t lib=0;
    if(pid!=proc::pid||lib!=proc::lib){cache.clear();pid=proc::pid;lib=proc::lib;}
    const auto key=std::make_pair(klass,std::string(name));auto found=cache.find(key);if(found!=cache.end())return found->second;
    uint64_t words[64]{};int result=-1;
    if(mem_read(klass,words,sizeof(words)))for(auto base:words) {
        if(!plausible(base)||(base&7))continue;
        // 1.1 FieldInfo: name+0, offset+8, parent+10, type+18, token+20.
        struct descriptor {uint64_t names[2],parent,type;int32_t offset;uint32_t token;};
        static_assert(sizeof(descriptor)==40);
        descriptor first{};
        if(!mem_read(base,&first,sizeof(first))||first.parent!=klass)continue;
        size_t stride=0;
        for(size_t candidate:{size_t(40),size_t(48),size_t(64)}) {
            descriptor next{};
            if(mem_read(base+candidate,&next,sizeof(next))&&next.parent==klass){stride=candidate;break;}
        }
        if(!stride)stride=40;
        for(int i=0;i<128;++i) {
            descriptor f{};if(!mem_read(base+i*stride,&f,sizeof(f))||f.parent!=klass)break;
            const int offset=int32_t(f.names[1]);if(offset<0x10||offset>0x400)continue;
            for(auto pointer:{f.names[0]}) {
                char field[96]{};
                if(!plausible(pointer)||!mem_read(pointer,field,sizeof(field))||!std::memchr(field,0,sizeof(field)))continue;
                if(std::strcmp(field,name)==0){result=offset;break;}
            }
            if(result>=0)break;
        }
        if(result>=0)break;
    }
    if(cache.size()>1024)cache.clear();if(result>=0)cache[key]=result;return result;
}
struct information {int armor=-1,money=-1,ammo=-1,ping=-1;uint8_t weapon=0;};
struct weapon_entry {uint64_t id=0,part=0;long long checked=0;};
inline std::map<uint64_t,weapon_entry> weapon_cache;
struct wallet_ref {uint64_t actor=0,part=0;};
inline std::map<uint8_t,wallet_ref> wallets;
inline std::map<uint8_t,int> actor_pings;inline long long actor_pings_at=0;
inline uint64_t context_world=0;inline int context_pid=-1;inline uint64_t context_lib=0;
inline bool allow_part_discovery=true;
inline uint64_t weapon_part(uint64_t player) {
    const auto id=rpm<uint64_t>(player+0x10),klass=rpm<uint64_t>(proc::lib+v100::weapon_part_typeinfo);
    auto& entry=weapon_cache[player];const auto now=diag::now_ms();
    if(entry.id!=id){entry={};entry.id=id;}
    if(entry.part&&!exact_class(entry.part,klass))entry.part=0;
    if(!entry.part&&allow_part_discovery&&now-entry.checked>500) {
        allow_part_discovery=false;entry.part=player::find_part(player,klass);entry.checked=now;
    }
    return entry.part;
}
inline information read_information(uint64_t player,bool armor,bool money,bool weapon,bool ammo=false,bool ping=false) {
    information out;
    if(armor) {
        const auto stats=rpm<uint64_t>(player+0x70);
        if(exact_class(stats,rpm<uint64_t>(proc::lib+v100::stats_typeinfo))) {
            uint16_t value=0;if(mem_read(stats+0x16,&value,sizeof(value))&&value<=1000)out.armor=value;
        }
    }
    if(weapon||ammo) {
        const auto part=weapon_part(player),active=rpm<uint64_t>(part+0x80);
        if(part&&exact_class(active,rpm<uint64_t>(proc::lib+weapon_typeinfo))){out.weapon=rpm<uint8_t>(active+0x10);
            const auto id=out.weapon;const bool gun=(id>=11&&id<=18)||(id>=32&&id<=37)||(id>=42&&id<=49)||(id>=51&&id<=54)||(id>=62&&id<=65);
            int16_t rounds=-1;float last=0;if(ammo&&gun&&mem_read(active+0x52,&rounds,2)&&rounds>=0&&rounds<=150&&mem_read(active+0x58,&last,4)&&std::isfinite(last)&&last>=-1000.f&&last<1.e6f&&rpm<uint64_t>(part+0x80)==active)out.ammo=rounds;
        }
    }
    if(money) {
        const auto owner=rpm<uint8_t>(player+0x14);auto i=wallets.find(owner);
        uint16_t balance=0;
        std::vector<uint64_t> current_parts;
        if(i!=wallets.end()&&type_name(i->second.actor)=="uwa"&&rpm<uint8_t>(i->second.actor+0x13)==owner&&
           references(rpm<uint64_t>(i->second.actor+0x28),current_parts,64)&&
           std::find(current_parts.begin(),current_parts.end(),i->second.part)!=current_parts.end()&&
           exact_class(i->second.part,rpm<uint64_t>(proc::lib+foc_typeinfo))&&mem_read(i->second.part+0x30,&balance,2))out.money=balance;
    }
    if(ping&&diag::now_ms()>=actor_pings_at&&diag::now_ms()-actor_pings_at<=1000){const auto i=actor_pings.find(rpm<uint8_t>(player+0x14));if(i!=actor_pings.end())out.ping=i->second;}
    return out;
}
// -1 means an unreadable state, 0 unprotected, 1 active spawn protection.
inline int spawn_protection(uint64_t player){
    const auto part=component(player,"ofr");if(!part)return 0;
    const auto state=rpm<uint64_t>(part+0x38);uint8_t active=255;
    if(type_name(state)!="jnw"||!mem_read(state+0x10,&active,1)||active>1)return -1;
    return active;
}
inline void refresh_wallets(uint64_t world) {
    // Resolve the actual actor manager through the live world network services.
    // Walk a bounded graph; no heap scan and no PlayerManager dependency.
    static uint64_t manager=0;static long long searched=0,refreshed=0;static uint64_t last_world=0,last_epoch=0;
    if(last_world!=world||last_epoch!=g_world_generation){last_epoch=g_world_generation;manager=0;searched=refreshed=0;last_world=world;wallets.clear();actor_pings.clear();}
    const auto now=diag::now_ms();if(now-refreshed<250)return;refreshed=now;
    if(type_name(manager)!="pyd")manager=0;
    if(!manager&&now-searched>2000) {
        searched=now;std::vector<std::pair<uint64_t,int>> todo{{rpm<uint64_t>(world+0xC0),0}};std::set<uint64_t> seen;
        for(size_t n=0;n<todo.size()&&n<128;++n) {
            const auto item=todo[n];if(!plausible(item.first)||!seen.insert(item.first).second)continue;
            const auto name=type_name(item.first);if(name=="pyd"){manager=item.first;break;}
            if(name.empty()||item.second>=3||name.find('[')!=std::string::npos||name=="String")continue;
            uint64_t children[24]{};if(!mem_read(item.first+0x10,children,sizeof(children)))continue;
            for(auto child:children)if(plausible(child)&&!(child&7)&&todo.size()<256)todo.push_back({child,item.second+1});
        }
    }
    std::vector<uint64_t> actors;
    if(manager)references(rpm<uint64_t>(manager+0x18),actors,128);
    if(actors.empty()) {
        // Client worlds carry actor records in the latest received yfq snapshot.
        const auto history=rpm<uint64_t>(rpm<uint64_t>(world+0x30)+0x10);
        if(type_name(history).rfind("wuu",0)!=0)return;
        const int field=field_offset(history,"jzsl");if(field<0)return;
        const auto array=rpm<uint64_t>(history+field),length=rpm<uint64_t>(array+0x18);
        if(type_name(array)!="wip[]"||length==0||length>512)return;
        std::vector<uint64_t> snapshots(size_t(length),0);
        if(!mem_read(array+0x20,snapshots.data(),snapshots.size()*8))return;
        uint64_t newest=0;uint32_t tick=0;
        for(auto snapshot:snapshots)if(type_name(snapshot)=="wip") {
            const auto candidate=rpm<uint32_t>(snapshot+0x18);
            if(!newest||int32_t(candidate-tick)>0){newest=snapshot;tick=candidate;}
        }
        const auto data=rpm<uint64_t>(newest+0x28);if(type_name(data).rfind("rcp",0)!=0)return;
        const int items_field=field_offset(data,"ayjg"),count_field=field_offset(data,"dyuz");
        if(items_field<0||count_field<0)return;
        const auto items=rpm<uint64_t>(data+items_field);const int count=rpm<int>(data+count_field);
        if(count<0||count>128||rpm<uint64_t>(items+0x18)<uint64_t(count))return;
        actors.resize(count);
        if(count&&!mem_read(items+0x20,actors.data(),actors.size()*8))return;
        if(rpm<uint64_t>(data+items_field)!=items||rpm<int>(data+count_field)!=count)return;
    }
    std::map<uint8_t,wallet_ref> next;std::map<uint8_t,int> next_pings;
    for(auto actor:actors) {
        if(type_name(actor)!="uwa")continue;
        const auto id=rpm<uint8_t>(actor+0x13);std::vector<uint64_t> parts;
        if(!references(rpm<uint64_t>(actor+0x28),parts,64))continue;
        for(auto part:parts){if(exact_class(part,rpm<uint64_t>(proc::lib+foc_typeinfo)))next[id]={actor,part};
            if(exact_class(part,rpm<uint64_t>(proc::lib+0xcd2ebc0))){uint32_t ping=0;if(mem_read(part+0x10,&ping,4)&&ping>=1&&ping<=999)next_pings[id]=int(ping);}
        }
    }
    wallets=std::move(next);actor_pings=std::move(next_pings);actor_pings_at=now;
}
inline bool world_time(uint64_t world,float& time) {
    const auto clock=rpm<uint64_t>(world+0x20);if(type_name(clock)!="aof")return false;
    const double value=rpm<double>(clock+0x28);
    if(!std::isfinite(value)||value<0||value>1.e8)return false;time=float(value);return true;
}
enum class object_kind {weapon,grenade,bomb};
struct world_item {uint64_t id;Vector3 position;object_kind kind;uint8_t weapon=0;float remaining=-1,duration=0;};
inline bool transform_position(uint64_t managed,Vector3& out) {
    if(type_name(managed)!="Transform")return false;
    return player::native_transform_position(rpm<uint64_t>(managed+0x10),out)&&projection_math::finite_position(out);
}
inline bool read_world_item(uint64_t object,uint64_t world,world_item& out) {
    if(rpm<uint64_t>(object+0x18)!=world)return false;
    out={};out.id=rpm<uint64_t>(object+0x10);const auto type=type_name(object);
    // Live 1.0 client drops use njg + cou + vsv/sgx. vsv+48 is a hit-event
    // weapon ID (usually zero), while sgx+10 identifies the dropped item.
    if(type=="ask") {
        const auto physics=rpm<uint64_t>(object+0x58),logic=rpm<uint64_t>(object+0x68);
        if(type_name(physics)!="xne"||type_name(logic)!="qkl"||
           rpm<uint64_t>(logic+0x18)!=object||rpm<uint64_t>(logic+0x20)!=world||
           rpm<uint64_t>(logic+0x78)!=physics)return false;
        const auto data=rpm<uint64_t>(logic+0x80),transform=rpm<uint64_t>(physics+0x48);
        if(type_name(data)!="ruz"||!mem_read(data+0x10,&out.weapon,1)||!weapon_label(out.weapon))return false;
        out.kind=object_kind::weapon;
        if(!transform_position(transform,out.position))return false;
        return rpm<uint64_t>(object+0x18)==world&&rpm<uint64_t>(object+0x10)==out.id&&
            rpm<uint64_t>(object+0x58)==physics&&rpm<uint64_t>(object+0x68)==logic&&
            rpm<uint64_t>(logic+0x80)==data&&rpm<uint64_t>(physics+0x48)==transform&&
            rpm<uint8_t>(data+0x10)==out.weapon;
    }
    // qak is the shared dropped-weapon base. The client/host implementations
    // inherit its aih/uyb fields; exact-name matching omitted all four of them.
    if(type=="sjg"||type=="koh"||type=="tkl"||type=="dft"||type=="wwj") {
        const auto data=rpm<uint64_t>(object+0x58),view=rpm<uint64_t>(object+0x60);
        if(type_name(data)!="ybl"||type_name(view)!="jlv")return false;
        out.weapon=rpm<uint8_t>(data+0x18);out.kind=object_kind::weapon;
        if(out.weapon<11||out.weapon>71||!weapon_label(out.weapon))return false;
        return transform_position(rpm<uint64_t>(view+0x18),out.position);
    }
    if(type=="edu") {
        const auto data=rpm<uint64_t>(object+0x68),physics=rpm<uint64_t>(object+0x58);
        if(type_name(data)!="fcd"||type_name(physics)!="kui")return false;
        out.weapon=rpm<uint8_t>(data+0x1C);out.kind=object_kind::grenade;
        if(out.weapon<91||out.weapon>95)return false;
        return transform_position(rpm<uint64_t>(physics+0x20),out.position);
    }
    if(type=="gio") {
        const auto state=rpm<uint64_t>(object+0x58);if(type_name(state)!="fqh")return false;
        struct bomb_data {uint64_t owner;float planted,disarm,aux;uint8_t exploded,defused;uint16_t pad;uint64_t defuser;Vector3 position;};
        bomb_data a{},b{};static_assert(offsetof(bomb_data,position)==0x20);
        if(!mem_read(state+0x10,&a,sizeof(a))||!mem_read(state+0x10,&b,sizeof(b))||std::memcmp(&a,&b,sizeof(a))||a.exploded||a.defused||!projection_math::finite_position(a.position))return false;
        out.position=a.position;out.kind=object_kind::bomb;out.weapon=100;
        const auto logic=component(object,"qik"),params=rpm<uint64_t>(logic+0x38);
        const float duration=rpm<float>(params+0x3C);float now=0;
        if(logic&&rpm<uint64_t>(logic+0x30)==state&&type_name(params)=="BombParameters"&&
           duration>=1&&duration<=300&&world_time(world,now)&&std::isfinite(a.planted)&&now>=a.planted) {
            out.duration=duration;out.remaining=duration-(now-a.planted);
            if(out.remaining<0||out.remaining>duration)out.remaining=-1;
        }
        return true;
    }
    return false;
}
struct death_event {
    uint64_t victim,killer,assistant;uint8_t weapon,pad;uint16_t meta;int32_t damage,bone;Vector3 hit,shot;uint8_t penetrated,padding[3];
};
static_assert(sizeof(death_event)==64&&offsetof(death_event,hit)==0x24);
inline uint64_t deaths_buffer=0,death_producer=0;inline bool deaths_primed=false;inline long long death_searched=0;
inline std::deque<uint64_t> seen_deaths;
struct sound_event {uint64_t target;bool kill;Vector3 point,shot;int damage=0,bone=-1;uint8_t weapon=0;};
inline std::deque<sound_event> sound_events;
inline void notify_sound(uint64_t target,bool kill,Vector3 point={},Vector3 shot={},int damage=0,int bone=-1,uint8_t weapon=0){if(sound_events.size()>=64)sound_events.pop_front();sound_events.push_back({target,kill,point,shot,damage,bone,weapon});}
inline uint64_t death_hash(const death_event& e){
    uint64_t hash=1469598103934665603ULL;for(auto value:{e.victim,e.killer,e.assistant,uint64_t(uint32_t(e.damage)),uint64_t(e.weapon),uint64_t(uint32_t(e.bone))}){hash^=value;hash*=1099511628211ULL;}
    for(float value:{e.hit.x,e.hit.y,e.hit.z,e.shot.x,e.shot.y,e.shot.z}){uint32_t bits;std::memcpy(&bits,&value,4);hash^=bits;hash*=1099511628211ULL;}return hash;
}
inline uint64_t find_death_buffer(uint64_t world){
    const auto hub=rpm<uint64_t>(world+0xB8);if(type_name(hub)!="qgg")return 0;const auto dict=rpm<uint64_t>(hub+0x10);
    struct header {uint64_t buckets,entries;int32_t count,version;};header a{},b{};
    if(!mem_read(dict+0x10,&a,sizeof(a))||a.count<0||a.count>512||rpm<uint64_t>(a.entries+0x18)<uint64_t(a.count))return 0;
    struct entry {int32_t hash,next;uint64_t key,value;};std::vector<entry> table(a.count);
    if(a.count&&!mem_read(a.entries+0x20,table.data(),table.size()*sizeof(entry)))return 0;
    if(!mem_read(dict+0x10,&b,sizeof(b))||std::memcmp(&a,&b,sizeof(a)))return 0;
    for(const auto& e:table)if(e.hash>=0&&type_name(e.value).rfind("bqq",0)==0){const int field=field_offset(e.value,"hqwi");if(field<0)continue;
        const auto buffer=rpm<uint64_t>(e.value+field);const int array=field_offset(buffer,"ayjg");if(array>=0&&type_name(rpm<uint64_t>(buffer+array))=="PlayerDeadEvent[]")return buffer;
    }return 0;
}
inline void poll_deaths(uint64_t world,uint64_t local){
    const auto producer=rpm<uint64_t>(local+0x10);if(producer!=death_producer){deaths_buffer=0;deaths_primed=false;seen_deaths.clear();death_producer=producer;death_searched=0;}
    const auto now=diag::now_ms();if(!deaths_buffer&&now-death_searched>=500){death_searched=now;deaths_buffer=find_death_buffer(world);}if(!deaths_buffer)return;
    const int af=field_offset(deaths_buffer,"ayjg"),cf=field_offset(deaths_buffer,"dyuz");if(af<0||cf<0){deaths_buffer=0;deaths_primed=false;return;}
    const auto array=rpm<uint64_t>(deaths_buffer+af);const int count=rpm<int>(deaths_buffer+cf);
    if(type_name(array)!="PlayerDeadEvent[]"||count<0||count>512||rpm<uint64_t>(array+0x18)<uint64_t(count)){deaths_buffer=0;deaths_primed=false;return;}
    std::vector<death_event> sample(count),check(count);
    if(count&&(!mem_read(array+0x20,sample.data(),sample.size()*sizeof(death_event))||!mem_read(array+0x20,check.data(),check.size()*sizeof(death_event))||std::memcmp(sample.data(),check.data(),sample.size()*sizeof(death_event))))return;
    if(rpm<uint64_t>(deaths_buffer+af)!=array||rpm<int>(deaths_buffer+cf)!=count)return;
    std::vector<uint64_t> keys;keys.reserve(sample.size());for(const auto& e:sample)keys.push_back(death_hash(e));
    // Track appended/rolling stream positions, not lifetime victim hashes.
    // A respawn can produce the same victim, damage and coordinates again.
    size_t start=keys.size();
    if(deaths_primed){
        if(keys.size()>=seen_deaths.size()&&std::equal(seen_deaths.begin(),seen_deaths.end(),keys.begin()))start=seen_deaths.size();
        else {start=std::min(keys.size(),seen_deaths.size());while(start&&!std::equal(seen_deaths.end()-start,seen_deaths.end(),keys.begin()))--start;}
    }
    for(size_t i=start;i<sample.size();++i){const auto& e=sample[i];if(!producer||e.killer!=producer||!e.victim||e.victim==producer||e.damage<=0||e.damage>5000||!projection_math::finite_position(e.hit)||!projection_math::finite_position(e.shot))continue;notify_sound(e.victim,true,e.hit,e.shot,e.damage,e.bone,e.weapon);}
    seen_deaths.assign(keys.begin(),keys.end());deaths_primed=true;
}

struct damage_event {
    uint64_t target,producer;int32_t damage;uint8_t weapon,pad;uint16_t meta;
    int32_t bone;Vector3 hit,shot;uint8_t penetrated,padding[3];float time;uint32_t tail;
};
static_assert(sizeof(damage_event)==64&&offsetof(damage_event,time)==0x38);
struct hit {damage_event event;long long received;};
inline std::deque<hit> hits;inline std::deque<uint64_t> seen_events;
inline uint64_t events_buffer=0,producer_id=0;inline bool primed=false;
inline uint64_t event_hash(const damage_event& e) {
    uint64_t hash=1469598103934665603ULL;
    const uint64_t keys[]={e.target,e.producer,uint64_t(uint32_t(e.damage)),uint64_t(e.weapon),uint64_t(uint32_t(e.bone))};
    for(auto value:keys){hash^=value;hash*=1099511628211ULL;}
    const float floats[]={e.time,e.hit.x,e.hit.y,e.hit.z,e.shot.x,e.shot.y,e.shot.z};
    for(auto value:floats){uint32_t bits;std::memcpy(&bits,&value,4);hash^=bits;hash*=1099511628211ULL;}return hash;
}
inline void poll_hits(uint64_t world,uint64_t local) {
    const auto id=rpm<uint64_t>(local+0x10);if(id!=producer_id){hits.clear();seen_events.clear();events_buffer=0;primed=false;producer_id=id;}
    const auto now=diag::now_ms();while(!hits.empty()&&now-hits.front().received>5000)hits.pop_front();
    static long long searched=0;
    if(!events_buffer&&now-searched>500) {
        searched=now;const auto hub=rpm<uint64_t>(world+0xB8);if(type_name(hub)!="qgg")return;
        const auto dict=rpm<uint64_t>(hub+0x10);
        struct dict_header {uint64_t buckets,entries;int32_t count,version;};dict_header before{},after{};
        if(!mem_read(dict+0x10,&before,sizeof(before))||before.count<0||before.count>512||rpm<uint64_t>(before.entries+0x18)<uint64_t(before.count))return;
        struct entry {int32_t hash,next;uint64_t key,value;};std::vector<entry> table(before.count);
        if(!mem_read(before.entries+0x20,table.data(),table.size()*sizeof(entry))||!mem_read(dict+0x10,&after,sizeof(after))||std::memcmp(&before,&after,sizeof(before)))return;
        for(const auto& e:table)if(e.hash>=0&&type_name(e.value).rfind("bqq",0)==0) {
            const int field=field_offset(e.value,"hqwi");if(field<0)continue;
            const auto buffer=rpm<uint64_t>(e.value+field);const int array_field=field_offset(buffer,"ayjg");
            if(array_field>=0&&type_name(rpm<uint64_t>(buffer+array_field))=="PlayerDamageEvent[]"){events_buffer=buffer;break;}
        }
    }
    if(!events_buffer)return;
    const int array_field=field_offset(events_buffer,"ayjg"),count_field=field_offset(events_buffer,"dyuz");
    if(array_field<0||count_field<0){events_buffer=0;return;}
    const auto array=rpm<uint64_t>(events_buffer+array_field);const int count=rpm<int>(events_buffer+count_field);
    if(type_name(array)!="PlayerDamageEvent[]"||count<0||count>512||rpm<uint64_t>(array+0x18)<uint64_t(count)){events_buffer=0;return;}
    std::vector<damage_event> sample(count),check(count);
    if(count&&(!mem_read(array+0x20,sample.data(),sample.size()*sizeof(damage_event))||!mem_read(array+0x20,check.data(),check.size()*sizeof(damage_event))||
       std::memcmp(sample.data(),check.data(),sample.size()*sizeof(damage_event))))return;
    if(rpm<uint64_t>(events_buffer+array_field)!=array||rpm<int>(events_buffer+count_field)!=count)return;
    for(const auto& e:sample) {
        if(e.producer!=id||!e.target||e.damage<=0||e.damage>5000||!std::isfinite(e.time)||!projection_math::finite_position(e.hit))continue;
        const auto hash=event_hash(e);if(std::find(seen_events.begin(),seen_events.end(),hash)!=seen_events.end())continue;
        seen_events.push_back(hash);if(seen_events.size()>512)seen_events.pop_front();
        if(primed){hits.push_back({e,now});if(hits.size()>8)hits.pop_front();notify_sound(e.target,false,e.hit,e.shot,e.damage,e.bone,e.weapon);}
    }
    primed=true;
}
inline void begin(uint64_t world) {
    allow_part_discovery=true;
    if(context_world!=world||context_pid!=proc::pid||context_lib!=proc::lib||context_epoch!=g_world_generation) {
        context_epoch=g_world_generation;
        context_world=world;context_pid=proc::pid;context_lib=proc::lib;
        deaths_buffer=death_producer=0;deaths_primed=false;death_searched=0;seen_deaths.clear();sound_events.clear();
        weapon_cache.clear();wallets.clear();hits.clear();seen_events.clear();events_buffer=0;producer_id=0;primed=false;
    }
    if(weapon_cache.size()>128)weapon_cache.clear();
}
}
