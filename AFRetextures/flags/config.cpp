class CfgPatches
{
	class AFRetextures_Flags
	{
		units[] = {"Flag_AF_GreenHandleGang"};
		weapons[] = {};
		requiredVersion = 0.1;
		requiredAddons[] = {"DZ_Data", "DZ_Gear_Camping"};
	};
};

class CfgVehicles
{
	class Flag_Base;

	// Vanilla flag model, new texture. Works on the flag pole like any vanilla flag.
	class Flag_AF_GreenHandleGang: Flag_Base
	{
		scope = 2;
		displayName = "Green Handle Gang Flag";
		descriptionShort = "A red diesel pickup against a setting sun: Green Handle Gang, Don't Tread On Me.";
		hiddenSelectionsTextures[] = {"AFRetextures\flags\data\flag_af_ghg_co.paa"};
	};
};
