#include "stdafx.h"
#include "alife_space.h"
#include "Car.h"
#include "CarWeapon.h"
#include "script_game_object.h"

using namespace luabind;


void CCar::script_register(lua_State* L)
{
    module(L)[class_<CCar, bases<CGameObject, CHolderCustom>>("CCar")
                  .enum_("wpn_action")[value("eWpnDesiredDir", int(CCarWeapon::eWpnDesiredDir)), value("eWpnDesiredPos", int(CCarWeapon::eWpnDesiredPos)),
                                       value("eWpnActivate", int(CCarWeapon::eWpnActivate)), value("eWpnFire", int(CCarWeapon::eWpnFire)),
                                       value("eWpnAutoFire", int(CCarWeapon::eWpnAutoFire)), value("eWpnToDefaultDir", int(CCarWeapon::eWpnToDefaultDir))]
                  .def("Action", &CCar::Action)
                  //		.def("SetParam",		(void (CCar::*)(int,Fvector2)) &CCar::SetParam)
                  .def("SetParam", (void (CCar::*)(int, Fvector))&CCar::SetParam)
                  .def("CanHit", &CCar::WpnCanHit)
                  .def("FireDirDiff", &CCar::FireDirDiff)
                  .def("IsObjectVisible", &CCar::isObjectVisible)
                  .def("HasWeapon", &CCar::HasWeapon)
                  .def("CurrentVel", &CCar::CurrentVel)
                  .def("GetfHealth", &CCar::GetfHealth)
                  .def("SetfHealth", &CCar::SetfHealth)
                  .def("SetExplodeTime", &CCar::SetExplodeTime)
                  .def("ExplodeTime", &CCar::ExplodeTime)
                  .def("CarExplode", &CCar::CarExplode)
                  .def("ID", [](CCar* self) { return self->ID(); })
                  .def("Section", [](CCar* self) { return self->cNameSect().c_str(); })
                  .def("IsEngineOn", &CCar::IsEngineOn)
                  .def("IsLightsOn", &CCar::IsLightsOn)
                  .def("SwitchEngine", &CCar::SwitchEngine)
                  .def("HasWeapon", &CCar::HasWeapon)
                  .def("TurretWeaponsCount", [](CCar* self) { return self->HasWeapon() ? self->m_car_weapon->ChannelsCount() : 0u; })
                  .def("HasTrunk", &CCar::HasTrunk)
                  .def("IsManualTransmission", [](CCar* self) { return !self->AutoTransmission(); })
                  .def("SwitchLights", &CCar::SwitchLights)
                  .def("GetFuel", &CCar::GetFuel)
                  .def("GetFuelTank", &CCar::GetFuelTank)
                  .def("SetFuel", [](CCar* self, float amount) { clamp(amount, 0.f, self->GetFuelTank()); self->SetFuel(amount); })
                  .def("AddFuel", &CCar::AddFuel) // returns litres actually added
                  // car parts: "wheel_fl", "wheel_fr", "wheel_bl", "wheel_br", "battery", "spark_plug"
                  .def("PartsEnabled", &CCar::PartsEnabled)
                  .def("HasPartSlot", &CCar::HasPartSlot)
                  .def("IsPartInstalled", &CCar::IsPartInstalled)
                  .def("GetPartCondition", &CCar::GetPartCondition)
                  .def("SetPartCondition", &CCar::SetPartCondition)
                  .def("InstallPart", &CCar::InstallPart)
                  .def("RemovePart", &CCar::RemovePart)
                  .def("GetLastStartResult", &CCar::GetLastStartResult)
                  .def("GaugesInfo", &CCar::ScriptGaugesInfo)
                  .def("GaugesTest", &CCar::ScriptGaugesTest)
                  .def("GaugesTestGear", &CCar::ScriptGaugesTestGear)
                  .def(constructor<>())];
}