#pragma once
#include <string>
#include <vector>
#include <array>

struct ItemData { std::string id; std::string name; bool junk; double junkScore; };
struct PartData { int item; int need; };
struct SetData { std::string id; std::string name; std::vector<PartData> parts; };
struct RelicData { std::string id; std::string name; std::array<std::vector<int>,3> drops; };
struct PeriodData { std::string id; std::vector<ItemData> items; std::vector<SetData> sets; std::vector<RelicData> relics; std::vector<int> featured; };
struct ScenarioData { std::string id; std::string label; std::string period; std::vector<std::pair<int,int>> goals; };

inline std::vector<PeriodData> makePeriods() {
  std::vector<PeriodData> out;
  {
    PeriodData p;
    p.id = "current";
    p.items.push_back(ItemData{"sevagoth_prime_blueprint","Sevagoth Prime 蓝图",false,-1});
    p.items.push_back(ItemData{"sevagoth_prime_chassis_blueprint","Sevagoth Prime 机体",false,-1});
    p.items.push_back(ItemData{"sevagoth_prime_neuroptics_blueprint","Sevagoth Prime 头部神经光元",false,-1});
    p.items.push_back(ItemData{"sevagoth_prime_systems_blueprint","Sevagoth Prime 系统",false,-1});
    p.items.push_back(ItemData{"epitaph_prime_blueprint","葬铭 Prime 蓝图",false,-1});
    p.items.push_back(ItemData{"epitaph_prime_barrel","葬铭 Prime 枪管",false,-1});
    p.items.push_back(ItemData{"epitaph_prime_receiver","葬铭 Prime 枪机",false,-1});
    p.items.push_back(ItemData{"nautilus_prime_blueprint","鹦鹉螺 Prime 蓝图",false,-1});
    p.items.push_back(ItemData{"nautilus_prime_systems","鹦鹉螺 Prime 系统",false,-1});
    p.items.push_back(ItemData{"nautilus_prime_carapace","鹦鹉螺 Prime 外壳",false,-1});
    p.items.push_back(ItemData{"nautilus_prime_cerebrum","鹦鹉螺 Prime 头部",false,-1});
    p.items.push_back(ItemData{"hydroid_prime_blueprint","Hydroid Prime 蓝图",false,-1});
    p.items.push_back(ItemData{"hydroid_prime_systems_blueprint","Hydroid Prime 系统",false,-1});
    p.items.push_back(ItemData{"hydroid_prime_neuroptics_blueprint","Hydroid Prime 头部神经光元",false,-1});
    p.items.push_back(ItemData{"hydroid_prime_chassis_blueprint","Hydroid Prime 机体",false,-1});
    p.items.push_back(ItemData{"nami_skyla_prime_blueprint","海波斯库拉对剑 Prime 蓝图",false,-1});
    p.items.push_back(ItemData{"nami_skyla_prime_handle","海波斯库拉对剑 Prime 握柄",false,-1});
    p.items.push_back(ItemData{"nami_skyla_prime_blade","海波斯库拉对剑 Prime 刀刃",false,-1});
    p.items.push_back(ItemData{"ballistica_prime_blueprint","布里斯提卡 Prime 蓝图",false,-1});
    p.items.push_back(ItemData{"ballistica_prime_lower_limb","布里斯提卡 Prime 下弓臂",false,-1});
    p.items.push_back(ItemData{"ballistica_prime_string","布里斯提卡 Prime 弓弦",false,-1});
    p.items.push_back(ItemData{"ballistica_prime_upper_limb","布里斯提卡 Prime 上弓臂",false,-1});
    p.items.push_back(ItemData{"ballistica_prime_receiver","布里斯提卡 Prime 枪机",false,-1});
    p.items.push_back(ItemData{"burston_prime_blueprint","伯斯顿 Prime 蓝图",true,-1});
    p.items.push_back(ItemData{"burston_prime_receiver","伯斯顿 Prime 枪机",true,-1});
    p.items.push_back(ItemData{"burston_prime_barrel","伯斯顿 Prime 枪管",true,-1});
    p.items.push_back(ItemData{"burston_prime_stock","伯斯顿 Prime 枪托",true,-1});
    p.items.push_back(ItemData{"bronco_prime_blueprint","野马 Prime 蓝图",true,-1});
    p.items.push_back(ItemData{"bronco_prime_receiver","野马 Prime 枪机",true,-1});
    p.items.push_back(ItemData{"bronco_prime_barrel","野马 Prime 枪管",true,-1});
    p.items.push_back(ItemData{"forma_blueprint","Forma 蓝图",true,-2});
    p.sets.push_back(SetData{"sevagoth_prime","Sevagoth Prime",{PartData{0,1}, PartData{1,1}, PartData{2,1}, PartData{3,1}}});
    p.sets.push_back(SetData{"epitaph_prime","葬铭 Prime",{PartData{4,1}, PartData{5,1}, PartData{6,1}}});
    p.sets.push_back(SetData{"nautilus_prime","鹦鹉螺 Prime",{PartData{7,1}, PartData{8,1}, PartData{9,1}, PartData{10,1}}});
    p.sets.push_back(SetData{"hydroid_prime","Hydroid Prime",{PartData{11,1}, PartData{12,1}, PartData{13,1}, PartData{14,1}}});
    p.sets.push_back(SetData{"nami_skyla_prime","海波斯库拉对剑 Prime",{PartData{15,1}, PartData{16,1}, PartData{17,1}}});
    p.sets.push_back(SetData{"ballistica_prime","布里斯提卡 Prime",{PartData{18,1}, PartData{19,1}, PartData{20,1}, PartData{21,1}, PartData{22,1}}});
    p.sets.push_back(SetData{"burston_prime","伯斯顿 Prime",{PartData{23,1}, PartData{24,1}, PartData{25,1}, PartData{26,1}}});
    p.sets.push_back(SetData{"bronco_prime","野马 Prime",{PartData{27,1}, PartData{28,1}, PartData{29,1}}});
    p.sets.push_back(SetData{"forma","Forma",{PartData{30,1}}});
    { RelicData rr; rr.id="relic_lith_s20"; rr.name="古纪 S20 遗物"; rr.drops[0]={19, 28, 30}; rr.drops[1]={0, 5}; rr.drops[2]={1}; p.relics.push_back(std::move(rr)); }
    { RelicData rr; rr.id="relic_meso_e8"; rr.name="前纪 E8 遗物"; rr.drops[0]={2, 15, 30}; rr.drops[1]={8, 11}; rr.drops[2]={6}; p.relics.push_back(std::move(rr)); }
    { RelicData rr; rr.id="relic_neo_h5"; rr.name="中纪 H5 遗物"; rr.drops[0]={4, 24, 30}; rr.drops[1]={20, 21}; rr.drops[2]={12}; p.relics.push_back(std::move(rr)); }
    { RelicData rr; rr.id="relic_neo_n25"; rr.name="中纪 N25 遗物"; rr.drops[0]={3, 23, 30}; rr.drops[1]={13, 22}; rr.drops[2]={7}; p.relics.push_back(std::move(rr)); }
    { RelicData rr; rr.id="relic_axi_b10"; rr.name="后纪 B10 遗物"; rr.drops[0]={9, 26, 30}; rr.drops[1]={16, 25}; rr.drops[2]={18}; p.relics.push_back(std::move(rr)); }
    { RelicData rr; rr.id="relic_axi_n14"; rr.name="后纪 N14 遗物"; rr.drops[0]={14, 27, 30}; rr.drops[1]={17, 29}; rr.drops[2]={10}; p.relics.push_back(std::move(rr)); }
    p.featured = {0, 1, 2, 3, 4, 5};
    out.push_back(std::move(p));
  }
  {
    PeriodData p;
    p.id = "next";
    p.items.push_back(ItemData{"limbo_prime_blueprint","Limbo Prime 蓝图",false,-1});
    p.items.push_back(ItemData{"limbo_prime_systems_blueprint","Limbo Prime 系统",false,-1});
    p.items.push_back(ItemData{"limbo_prime_neuroptics_blueprint","Limbo Prime 头部神经光元",false,-1});
    p.items.push_back(ItemData{"limbo_prime_chassis_blueprint","Limbo Prime 机体",false,-1});
    p.items.push_back(ItemData{"trinity_prime_blueprint","Trinity Prime 蓝图",false,-1});
    p.items.push_back(ItemData{"trinity_prime_neuroptics_blueprint","Trinity Prime 头部神经光元",false,-1});
    p.items.push_back(ItemData{"trinity_prime_chassis_blueprint","Trinity Prime 机体",false,-1});
    p.items.push_back(ItemData{"trinity_prime_systems_blueprint","Trinity Prime 系统",false,-1});
    p.items.push_back(ItemData{"destreza_prime_blueprint","技巧之剑 Prime 蓝图",false,-1});
    p.items.push_back(ItemData{"destreza_prime_handle","技巧之剑 Prime 握柄",false,-1});
    p.items.push_back(ItemData{"destreza_prime_blade","技巧之剑 Prime 刀刃",false,-1});
    p.items.push_back(ItemData{"pyrana_prime_blueprint","食人鱼 Prime 蓝图",false,-1});
    p.items.push_back(ItemData{"pyrana_prime_receiver","食人鱼 Prime 枪机",false,-1});
    p.items.push_back(ItemData{"pyrana_prime_barrel","食人鱼 Prime 枪管",false,-1});
    p.items.push_back(ItemData{"dual_kamas_prime_blueprint","双短柄战镰 Prime 蓝图",false,-1});
    p.items.push_back(ItemData{"dual_kamas_prime_blade","双短柄战镰 Prime 刀刃",false,-1});
    p.items.push_back(ItemData{"dual_kamas_prime_handle","双短柄战镰 Prime 握柄",false,-1});
    p.items.push_back(ItemData{"kavasa_prime_kubrow_collar_blueprint","喀婆萨 Prime 项圈 蓝图",false,-1});
    p.items.push_back(ItemData{"kavasa_prime_kubrow_collar_buckle","喀婆萨 Prime 项圈扣",false,-1});
    p.items.push_back(ItemData{"kavasa_prime_kubrow_collar_band","喀婆萨 Prime 项圈带",false,-1});
    p.items.push_back(ItemData{"atlas_prime_blueprint","Atlas Prime 蓝图",false,-1});
    p.items.push_back(ItemData{"atlas_prime_systems_blueprint","Atlas Prime 系统",false,-1});
    p.items.push_back(ItemData{"atlas_prime_neuroptics_blueprint","Atlas Prime 头部神经光元",false,-1});
    p.items.push_back(ItemData{"atlas_prime_chassis_blueprint","Atlas Prime 机体",false,-1});
    p.items.push_back(ItemData{"vauban_prime_blueprint","Vauban Prime 蓝图",false,-1});
    p.items.push_back(ItemData{"vauban_prime_systems_blueprint","Vauban Prime 系统",false,-1});
    p.items.push_back(ItemData{"vauban_prime_chassis_blueprint","Vauban Prime 机体",false,-1});
    p.items.push_back(ItemData{"vauban_prime_neuroptics_blueprint","Vauban Prime 头部神经光元",false,-1});
    p.items.push_back(ItemData{"tekko_prime_blueprint","铁钩手甲 Prime 蓝图",false,-1});
    p.items.push_back(ItemData{"tekko_prime_gauntlet","铁钩手甲 Prime 拳套",false,-1});
    p.items.push_back(ItemData{"tekko_prime_blade","铁钩手甲 Prime 刀刃",false,-1});
    p.items.push_back(ItemData{"dethcube_prime_blueprint","死亡魔方 Prime 蓝图",false,-1});
    p.items.push_back(ItemData{"dethcube_prime_carapace","死亡魔方 Prime 外壳",false,-1});
    p.items.push_back(ItemData{"dethcube_prime_systems","死亡魔方 Prime 系统",false,-1});
    p.items.push_back(ItemData{"dethcube_prime_cerebrum","死亡魔方 Prime 头部",false,-1});
    p.items.push_back(ItemData{"akstiletto_prime_blueprint","史提托双枪 Prime 蓝图",false,-1});
    p.items.push_back(ItemData{"akstiletto_prime_barrel","史提托双枪 Prime 枪管",false,-1});
    p.items.push_back(ItemData{"akstiletto_prime_receiver","史提托双枪 Prime 枪机",false,-1});
    p.items.push_back(ItemData{"akstiletto_prime_link","史提托双枪 Prime 连接器",false,-1});
    p.items.push_back(ItemData{"fragor_prime_blueprint","重击巨锤 Prime 蓝图",false,-1});
    p.items.push_back(ItemData{"fragor_prime_head","重击巨锤 Prime 锤头",false,-1});
    p.items.push_back(ItemData{"fragor_prime_handle","重击巨锤 Prime 握柄",false,-1});
    p.items.push_back(ItemData{"gauss_prime_blueprint","Gauss Prime 蓝图",false,-1});
    p.items.push_back(ItemData{"gauss_prime_systems_blueprint","Gauss Prime 系统",false,-1});
    p.items.push_back(ItemData{"gauss_prime_chassis_blueprint","Gauss Prime 机体",false,-1});
    p.items.push_back(ItemData{"gauss_prime_neuroptics_blueprint","Gauss Prime 头部神经光元",false,-1});
    p.items.push_back(ItemData{"grendel_prime_blueprint","Grendel Prime 蓝图",false,-1});
    p.items.push_back(ItemData{"grendel_prime_neuroptics_blueprint","Grendel Prime 头部神经光元",false,-1});
    p.items.push_back(ItemData{"grendel_prime_chassis_blueprint","Grendel Prime 机体",false,-1});
    p.items.push_back(ItemData{"grendel_prime_systems_blueprint","Grendel Prime 系统",false,-1});
    p.items.push_back(ItemData{"acceltra_prime_blueprint","迅发电浆炮 Prime 蓝图",false,-1});
    p.items.push_back(ItemData{"acceltra_prime_barrel","迅发电浆炮 Prime 枪管",false,-1});
    p.items.push_back(ItemData{"acceltra_prime_stock","迅发电浆炮 Prime 枪托",false,-1});
    p.items.push_back(ItemData{"acceltra_prime_receiver","迅发电浆炮 Prime 枪机",false,-1});
    p.items.push_back(ItemData{"akarius_prime_blueprint","阿利乌双枪 Prime 蓝图",false,-1});
    p.items.push_back(ItemData{"akarius_prime_link","阿利乌双枪 Prime 连接器",false,-1});
    p.items.push_back(ItemData{"akarius_prime_receiver","阿利乌双枪 Prime 枪机",false,-1});
    p.items.push_back(ItemData{"akarius_prime_barrel","阿利乌双枪 Prime 枪管",false,-1});
    p.items.push_back(ItemData{"zylok_prime_blueprint","席尔火枪 Prime 蓝图",false,-1});
    p.items.push_back(ItemData{"zylok_prime_receiver","席尔火枪 Prime 枪机",false,-1});
    p.items.push_back(ItemData{"zylok_prime_barrel","席尔火枪 Prime 枪管",false,-1});
    p.items.push_back(ItemData{"masseter_prime_blueprint","咀嚼金杖 Prime 蓝图",false,-1});
    p.items.push_back(ItemData{"masseter_prime_handle","咀嚼金杖 Prime 握柄",false,-1});
    p.items.push_back(ItemData{"masseter_prime_blade","咀嚼金杖 Prime 刀刃",false,-1});
    p.items.push_back(ItemData{"chroma_prime_blueprint","Chroma Prime 蓝图",false,-1});
    p.items.push_back(ItemData{"chroma_prime_neuroptics_blueprint","Chroma Prime 头部神经光元",false,-1});
    p.items.push_back(ItemData{"chroma_prime_systems_blueprint","Chroma Prime 系统",false,-1});
    p.items.push_back(ItemData{"chroma_prime_chassis_blueprint","Chroma Prime 机体",false,-1});
    p.items.push_back(ItemData{"zephyr_prime_blueprint","Zephyr Prime 蓝图",false,-1});
    p.items.push_back(ItemData{"zephyr_prime_neuroptics_blueprint","Zephyr Prime 头部神经光元",false,-1});
    p.items.push_back(ItemData{"zephyr_prime_chassis_blueprint","Zephyr Prime 机体",false,-1});
    p.items.push_back(ItemData{"zephyr_prime_systems_blueprint","Zephyr Prime 系统",false,-1});
    p.items.push_back(ItemData{"gram_prime_blueprint","格拉姆 Prime 蓝图",false,-1});
    p.items.push_back(ItemData{"gram_prime_handle","格拉姆 Prime 握柄",false,-1});
    p.items.push_back(ItemData{"gram_prime_blade","格拉姆 Prime 刀刃",false,-1});
    p.items.push_back(ItemData{"rubico_prime_blueprint","绝路 Prime 蓝图",false,-1});
    p.items.push_back(ItemData{"rubico_prime_stock","绝路 Prime 枪托",false,-1});
    p.items.push_back(ItemData{"rubico_prime_barrel","绝路 Prime 枪管",false,-1});
    p.items.push_back(ItemData{"rubico_prime_receiver","绝路 Prime 枪机",false,-1});
    p.items.push_back(ItemData{"tiberon_prime_blueprint","狂鲨 Prime 蓝图",false,-1});
    p.items.push_back(ItemData{"tiberon_prime_receiver","狂鲨 Prime 枪机",false,-1});
    p.items.push_back(ItemData{"tiberon_prime_stock","狂鲨 Prime 枪托",false,-1});
    p.items.push_back(ItemData{"tiberon_prime_barrel","狂鲨 Prime 枪管",false,-1});
    p.items.push_back(ItemData{"kronen_prime_blueprint","皇家拐刃 Prime 蓝图",false,-1});
    p.items.push_back(ItemData{"kronen_prime_handle","皇家拐刃 Prime 握柄",false,-1});
    p.items.push_back(ItemData{"kronen_prime_blade","皇家拐刃 Prime 刀刃",false,-1});
    p.items.push_back(ItemData{"burston_prime_blueprint","伯斯顿 Prime 蓝图",true,-1});
    p.items.push_back(ItemData{"burston_prime_stock","伯斯顿 Prime 枪托",true,-1});
    p.items.push_back(ItemData{"burston_prime_receiver","伯斯顿 Prime 枪机",true,-1});
    p.items.push_back(ItemData{"burston_prime_barrel","伯斯顿 Prime 枪管",true,-1});
    p.items.push_back(ItemData{"braton_prime_blueprint","布莱顿 Prime 蓝图",true,-1});
    p.items.push_back(ItemData{"braton_prime_stock","布莱顿 Prime 枪托",true,-1});
    p.items.push_back(ItemData{"braton_prime_receiver","布莱顿 Prime 枪机",true,-1});
    p.items.push_back(ItemData{"braton_prime_barrel","布莱顿 Prime 枪管",true,-1});
    p.items.push_back(ItemData{"paris_prime_blueprint","帕里斯 Prime 蓝图",true,-1});
    p.items.push_back(ItemData{"paris_prime_grip","帕里斯 Prime 弓身",true,-1});
    p.items.push_back(ItemData{"paris_prime_lower_limb","帕里斯 Prime 下弓臂",true,-1});
    p.items.push_back(ItemData{"paris_prime_upper_limb","帕里斯 Prime 上弓臂",true,-1});
    p.items.push_back(ItemData{"paris_prime_string","帕里斯 Prime 弓弦",true,-1});
    p.items.push_back(ItemData{"fang_prime_blueprint","狼牙 Prime 蓝图",true,-1});
    p.items.push_back(ItemData{"fang_prime_handle","狼牙 Prime 握柄",true,-1});
    p.items.push_back(ItemData{"fang_prime_blade","狼牙 Prime 刀刃",true,-1});
    p.items.push_back(ItemData{"vasto_prime_blueprint","瓦斯托 Prime 蓝图",false,-1});
    p.items.push_back(ItemData{"vasto_prime_barrel","瓦斯托 Prime 枪管",false,-1});
    p.items.push_back(ItemData{"vasto_prime_receiver","瓦斯托 Prime 枪机",false,-1});
    p.items.push_back(ItemData{"bronco_prime_blueprint","野马 Prime 蓝图",true,-1});
    p.items.push_back(ItemData{"bronco_prime_barrel","野马 Prime 枪管",true,-1});
    p.items.push_back(ItemData{"bronco_prime_receiver","野马 Prime 枪机",true,-1});
    p.items.push_back(ItemData{"lex_prime_blueprint","雷克斯 Prime 蓝图",true,-1});
    p.items.push_back(ItemData{"lex_prime_receiver","雷克斯 Prime 枪机",true,-1});
    p.items.push_back(ItemData{"lex_prime_barrel","雷克斯 Prime 枪管",true,-1});
    p.items.push_back(ItemData{"forma_blueprint","Forma 蓝图",true,-2});
    p.sets.push_back(SetData{"limbo_prime","Limbo Prime",{PartData{0,1}, PartData{1,1}, PartData{2,1}, PartData{3,1}}});
    p.sets.push_back(SetData{"trinity_prime","Trinity Prime",{PartData{4,1}, PartData{5,1}, PartData{6,1}, PartData{7,1}}});
    p.sets.push_back(SetData{"destreza_prime","技巧之剑 Prime",{PartData{8,1}, PartData{9,1}, PartData{10,1}}});
    p.sets.push_back(SetData{"pyrana_prime","食人鱼 Prime",{PartData{11,1}, PartData{12,1}, PartData{13,1}}});
    p.sets.push_back(SetData{"dual_kamas_prime","双短柄战镰 Prime",{PartData{14,1}, PartData{15,1}, PartData{16,1}}});
    p.sets.push_back(SetData{"kavasa_prime_kubrow_collar","喀婆萨 Prime 项圈",{PartData{17,1}, PartData{18,1}, PartData{19,1}}});
    p.sets.push_back(SetData{"atlas_prime","Atlas Prime",{PartData{20,1}, PartData{21,1}, PartData{22,1}, PartData{23,1}}});
    p.sets.push_back(SetData{"vauban_prime","Vauban Prime",{PartData{24,1}, PartData{25,1}, PartData{26,1}, PartData{27,1}}});
    p.sets.push_back(SetData{"tekko_prime","铁钩手甲 Prime",{PartData{28,1}, PartData{29,1}, PartData{30,1}}});
    p.sets.push_back(SetData{"dethcube_prime","死亡魔方 Prime",{PartData{31,1}, PartData{32,1}, PartData{33,1}, PartData{34,1}}});
    p.sets.push_back(SetData{"akstiletto_prime","史提托双枪 Prime",{PartData{35,1}, PartData{36,1}, PartData{37,1}, PartData{38,1}}});
    p.sets.push_back(SetData{"fragor_prime","重击巨锤 Prime",{PartData{39,1}, PartData{40,1}, PartData{41,1}}});
    p.sets.push_back(SetData{"gauss_prime","Gauss Prime",{PartData{42,1}, PartData{43,1}, PartData{44,1}, PartData{45,1}}});
    p.sets.push_back(SetData{"grendel_prime","Grendel Prime",{PartData{46,1}, PartData{47,1}, PartData{48,1}, PartData{49,1}}});
    p.sets.push_back(SetData{"acceltra_prime","迅发电浆炮 Prime",{PartData{50,1}, PartData{51,1}, PartData{52,1}, PartData{53,1}}});
    p.sets.push_back(SetData{"akarius_prime","阿利乌双枪 Prime",{PartData{54,1}, PartData{55,1}, PartData{56,1}, PartData{57,1}}});
    p.sets.push_back(SetData{"zylok_prime","席尔火枪 Prime",{PartData{58,1}, PartData{59,1}, PartData{60,1}}});
    p.sets.push_back(SetData{"masseter_prime","咀嚼金杖 Prime",{PartData{61,1}, PartData{62,1}, PartData{63,1}}});
    p.sets.push_back(SetData{"chroma_prime","Chroma Prime",{PartData{64,1}, PartData{65,1}, PartData{66,1}, PartData{67,1}}});
    p.sets.push_back(SetData{"zephyr_prime","Zephyr Prime",{PartData{68,1}, PartData{69,1}, PartData{70,1}, PartData{71,1}}});
    p.sets.push_back(SetData{"gram_prime","格拉姆 Prime",{PartData{72,1}, PartData{73,1}, PartData{74,1}}});
    p.sets.push_back(SetData{"rubico_prime","绝路 Prime",{PartData{75,1}, PartData{76,1}, PartData{77,1}, PartData{78,1}}});
    p.sets.push_back(SetData{"tiberon_prime","狂鲨 Prime",{PartData{79,1}, PartData{80,1}, PartData{81,1}, PartData{82,1}}});
    p.sets.push_back(SetData{"kronen_prime","皇家拐刃 Prime",{PartData{83,1}, PartData{84,1}, PartData{85,1}}});
    p.sets.push_back(SetData{"burston_prime","伯斯顿 Prime",{PartData{86,1}, PartData{87,1}, PartData{88,1}, PartData{89,1}}});
    p.sets.push_back(SetData{"braton_prime","布莱顿 Prime",{PartData{90,1}, PartData{91,1}, PartData{92,1}, PartData{93,1}}});
    p.sets.push_back(SetData{"paris_prime","帕里斯 Prime",{PartData{94,1}, PartData{95,1}, PartData{96,1}, PartData{97,1}, PartData{98,1}}});
    p.sets.push_back(SetData{"fang_prime","狼牙 Prime",{PartData{99,1}, PartData{100,1}, PartData{101,1}}});
    p.sets.push_back(SetData{"vasto_prime","瓦斯托 Prime",{PartData{102,1}, PartData{103,1}, PartData{104,1}}});
    p.sets.push_back(SetData{"bronco_prime","野马 Prime",{PartData{105,1}, PartData{106,1}, PartData{107,1}}});
    p.sets.push_back(SetData{"lex_prime","雷克斯 Prime",{PartData{108,1}, PartData{109,1}, PartData{110,1}}});
    p.sets.push_back(SetData{"forma","Forma",{PartData{111,1}}});
    { RelicData rr; rr.id="relic_lith_a11"; rr.name="古纪 A11 遗物"; rr.drops[0]={60, 96, 111}; rr.drops[1]={55, 48}; rr.drops[2]={51}; p.relics.push_back(std::move(rr)); }
    { RelicData rr; rr.id="relic_lith_a5"; rr.name="古纪 A5 遗物"; rr.drops[0]={29, 111, 103}; rr.drops[1]={36, 100}; rr.drops[2]={22}; p.relics.push_back(std::move(rr)); }
    { RelicData rr; rr.id="relic_lith_c8"; rr.name="古纪 C8 遗物"; rr.drops[0]={69, 79, 88}; rr.drops[1]={76, 111}; rr.drops[2]={65}; p.relics.push_back(std::move(rr)); }
    { RelicData rr; rr.id="relic_lith_k8"; rr.name="古纪 K8 遗物"; rr.drops[0]={92, 111, 109}; rr.drops[1]={2, 5}; rr.drops[2]={18}; p.relics.push_back(std::move(rr)); }
    { RelicData rr; rr.id="relic_lith_l3"; rr.name="古纪 L3 遗物"; rr.drops[0]={13, 14, 110}; rr.drops[1]={6, 19}; rr.drops[2]={3}; p.relics.push_back(std::move(rr)); }
    { RelicData rr; rr.id="relic_lith_t6"; rr.name="古纪 T6 遗物"; rr.drops[0]={77, 111, 90}; rr.drops[1]={84, 89}; rr.drops[2]={81}; p.relics.push_back(std::move(rr)); }
    { RelicData rr; rr.id="relic_lith_v9"; rr.name="古纪 V9 遗物"; rr.drops[0]={20, 111, 104}; rr.drops[1]={32, 92}; rr.drops[2]={25}; p.relics.push_back(std::move(rr)); }
    { RelicData rr; rr.id="relic_meso_a11"; rr.name="前纪 A11 遗物"; rr.drops[0]={44, 97, 111}; rr.drops[1]={61, 52}; rr.drops[2]={54}; p.relics.push_back(std::move(rr)); }
    { RelicData rr; rr.id="relic_meso_p6"; rr.name="前纪 P6 遗物"; rr.drops[0]={9, 90, 111}; rr.drops[1]={17, 4}; rr.drops[2]={11}; p.relics.push_back(std::move(rr)); }
    { RelicData rr; rr.id="relic_meso_r4"; rr.name="前纪 R4 遗物"; rr.drops[0]={74, 70, 93}; rr.drops[1]={66, 111}; rr.drops[2]={75}; p.relics.push_back(std::move(rr)); }
    { RelicData rr; rr.id="relic_meso_t6"; rr.name="前纪 T6 遗物"; rr.drops[0]={33, 111, 99}; rr.drops[1]={37, 26}; rr.drops[2]={30}; p.relics.push_back(std::move(rr)); }
    { RelicData rr; rr.id="relic_meso_v8"; rr.name="前纪 V8 遗物"; rr.drops[0]={40, 111, 101}; rr.drops[1]={28, 102}; rr.drops[2]={27}; p.relics.push_back(std::move(rr)); }
    { RelicData rr; rr.id="relic_meso_z6"; rr.name="前纪 Z6 遗物"; rr.drops[0]={50, 98, 111}; rr.drops[1]={45, 106}; rr.drops[2]={58}; p.relics.push_back(std::move(rr)); }
    { RelicData rr; rr.id="relic_neo_a7"; rr.name="中纪 A7 遗物"; rr.drops[0]={109, 111, 93}; rr.drops[1]={23, 34}; rr.drops[2]={35}; p.relics.push_back(std::move(rr)); }
    { RelicData rr; rr.id="relic_neo_d4"; rr.name="中纪 D4 遗物"; rr.drops[0]={7, 93, 111}; rr.drops[1]={16, 0}; rr.drops[2]={10}; p.relics.push_back(std::move(rr)); }
    { RelicData rr; rr.id="relic_neo_d6"; rr.name="中纪 D6 遗物"; rr.drops[0]={110, 111, 90}; rr.drops[1]={38, 41}; rr.drops[2]={31}; p.relics.push_back(std::move(rr)); }
    { RelicData rr; rr.id="relic_neo_g10"; rr.name="中纪 G10 遗物"; rr.drops[0]={62, 94, 111}; rr.drops[1]={42, 56}; rr.drops[2]={46}; p.relics.push_back(std::move(rr)); }
    { RelicData rr; rr.id="relic_neo_k3"; rr.name="中纪 K3 遗物"; rr.drops[0]={78, 111, 86}; rr.drops[1]={82, 92}; rr.drops[2]={85}; p.relics.push_back(std::move(rr)); }
    { RelicData rr; rr.id="relic_neo_m6"; rr.name="中纪 M6 遗物"; rr.drops[0]={57, 107, 111}; rr.drops[1]={53, 49}; rr.drops[2]={63}; p.relics.push_back(std::move(rr)); }
    { RelicData rr; rr.id="relic_neo_z8"; rr.name="中纪 Z8 遗物"; rr.drops[0]={83, 67, 91}; rr.drops[1]={72, 111}; rr.drops[2]={71}; p.relics.push_back(std::move(rr)); }
    { RelicData rr; rr.id="relic_axi_d3"; rr.name="后纪 D3 遗物"; rr.drops[0]={1, 108, 91}; rr.drops[1]={12, 8}; rr.drops[2]={15}; p.relics.push_back(std::move(rr)); }
    { RelicData rr; rr.id="relic_axi_f1"; rr.name="后纪 F1 遗物"; rr.drops[0]={108, 111, 91}; rr.drops[1]={21, 24}; rr.drops[2]={39}; p.relics.push_back(std::move(rr)); }
    { RelicData rr; rr.id="relic_axi_g15"; rr.name="后纪 G15 遗物"; rr.drops[0]={47, 105, 111}; rr.drops[1]={59, 95}; rr.drops[2]={43}; p.relics.push_back(std::move(rr)); }
    { RelicData rr; rr.id="relic_axi_g5"; rr.name="后纪 G5 遗物"; rr.drops[0]={64, 80, 87}; rr.drops[1]={68, 111}; rr.drops[2]={73}; p.relics.push_back(std::move(rr)); }
    p.featured = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 21, 22, 23};
    out.push_back(std::move(p));
  }
  return out;
}

inline std::vector<ScenarioData> makeScenarios(const std::vector<PeriodData>& periods) {
  std::vector<ScenarioData> out;
  out.push_back(ScenarioData{"current:sevagoth_prime","当期 · Sevagoth Prime","current",{{0,1}}});
  out.push_back(ScenarioData{"current:hydroid_prime","当期 · Hydroid Prime","current",{{3,1}}});
  out.push_back(ScenarioData{"next:limbo_prime","下一期 · Limbo Prime","next",{{0,1}}});
  out.push_back(ScenarioData{"next:trinity_prime","下一期 · Trinity Prime","next",{{1,1}}});
  out.push_back(ScenarioData{"next:atlas_prime","下一期 · Atlas Prime","next",{{6,1}}});
  out.push_back(ScenarioData{"next:vauban_prime","下一期 · Vauban Prime","next",{{7,1}}});
  out.push_back(ScenarioData{"next:gauss_prime","下一期 · Gauss Prime","next",{{12,1}}});
  out.push_back(ScenarioData{"next:grendel_prime","下一期 · Grendel Prime","next",{{13,1}}});
  out.push_back(ScenarioData{"next:chroma_prime","下一期 · Chroma Prime","next",{{18,1}}});
  out.push_back(ScenarioData{"next:zephyr_prime","下一期 · Zephyr Prime","next",{{19,1}}});
  out.push_back(ScenarioData{"next:chroma_prime_zephyr_prime","下一期 · Chroma Prime + Zephyr Prime","next",{{18,1}, {19,1}}});
  return out;
}
