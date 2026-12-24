//========= Copyright Crowbar Collective, All rights reserved. ============//
//
// Purpose: New renderer lights (server side).
//
//=============================================================================//

#include "cbase.h"
#include "newlights.h"
#include "world.h"
#include "hl2_shareddefs.h"
#include "props.h"
#include "beam_shared.h"

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

// CS:GO's public/dt_send.h proxy (defined in dt_send.cpp)
void SendProxy_Color32ToInt32( const SendProp *pProp, const void *pStruct, const void *pData, DVariant *pOut, int iElement, int objectID );

CBaseEntity *selectedNewLight = NULL;

ConVar nr_light_spot_bbox_optimizie( "nr_light_spot_bbox_optimizie", "2", 0, "Default: 2 0 - 3  (1 is broken)  (3: nuclear RED BUTTON)", true, 0.0f, true, 3.0f );

ConVar nr_light_spot_mesh_volumesize_large( "nr_light_spot_mesh_volumesize_large", "0", 0, "" );

ConVar nr_light_settings_transition_exp( "nr_light_settings_transition_exp", "2", 0, "min 1" );

//-----------------------------------------------------------------------------
// CNewLightDir
//-----------------------------------------------------------------------------
LINK_ENTITY_TO_CLASS( newlight_dir, CNewLightDir );	// sizeof 1012

IMPLEMENT_SERVERCLASS_ST( CNewLightDir, DT_NewLightDir )
	SendPropBool( SENDINFO( m_bLightEnv ) ),	// +0x3a0
	SendPropFloat( SENDINFO( m_fPushbackDist ), 0, SPROP_NOSCALE ),	// +0x3a4
	SendPropBool( SENDINFO( m_bEnableGodRays ) ),	// +0x3a8
	SendPropFloat( SENDINFO( m_fDensity ), 0, SPROP_NOSCALE ),	// +0x3ac
	SendPropFloat( SENDINFO( m_fWeight ), 0, SPROP_NOSCALE ),	// +0x3b0
	SendPropFloat( SENDINFO( m_fDecay ), 0, SPROP_NOSCALE ),	// +0x3b4
	SendPropFloat( SENDINFO( m_fExposure ), 0, SPROP_NOSCALE ),	// +0x3b8
	SendPropFloat( SENDINFO( m_fDistFactor ), 0, SPROP_NOSCALE ),	// +0x3bc
	SendPropFloat( SENDINFO( m_fDiskRadius ), 0, SPROP_NOSCALE ),	// +0x3c0
	SendPropFloat( SENDINFO( m_fDiskInnerSizePercent ), 0, SPROP_NOSCALE ),	// +0x3c4
	SendPropInt( SENDINFO( m_tColorInner ), 32, SPROP_UNSIGNED, SendProxy_Color32ToInt32 ),	// +0x3c8
	SendPropInt( SENDINFO( m_tColorOuter ), 32, SPROP_UNSIGNED, SendProxy_Color32ToInt32 ),	// +0x3cc
	SendPropInt( SENDINFO( m_tColorRays ), 32, SPROP_UNSIGNED, SendProxy_Color32ToInt32 ),	// +0x3d0
	SendPropBool( SENDINFO( m_bUseToneMapRays ) ),	// +0x3d4
	SendPropBool( SENDINFO( m_bBoundsReady ) ),	// +0x3d5
	SendPropVector( SENDINFO( m_vecBounds_Min ), -1 ),	// +0x3d8 netvar_flags=1
	SendPropVector( SENDINFO( m_vecBounds_Max ), -1 ),	// +0x3e4 netvar_flags=1
	SendPropStringT( SENDINFO( lightName ) ),	// +0x3f0
END_SEND_TABLE()

BEGIN_DATADESC( CNewLightDir )	// base CBaseEntity
	DEFINE_KEYFIELD( m_bLightEnv, FIELD_BOOLEAN, "LightEnvEnabled" ),	// +0x3a0
	DEFINE_KEYFIELD( m_fPushbackDist, FIELD_FLOAT, "PushbackDist" ),	// +0x3a4
	DEFINE_KEYFIELD( m_bEnableGodRays, FIELD_BOOLEAN, "EnableGodRays" ),	// +0x3a8
	DEFINE_KEYFIELD( m_fDensity, FIELD_FLOAT, "Density" ),	// +0x3ac
	DEFINE_KEYFIELD( m_fWeight, FIELD_FLOAT, "Weight" ),	// +0x3b0
	DEFINE_KEYFIELD( m_fDecay, FIELD_FLOAT, "Decay" ),	// +0x3b4
	DEFINE_KEYFIELD( m_fExposure, FIELD_FLOAT, "Exposure" ),	// +0x3b8
	DEFINE_KEYFIELD( m_fDistFactor, FIELD_FLOAT, "DistFactor" ),	// +0x3bc
	DEFINE_KEYFIELD( m_fDiskRadius, FIELD_FLOAT, "DiskRadius" ),	// +0x3c0
	DEFINE_KEYFIELD( m_fDiskInnerSizePercent, FIELD_FLOAT, "DiskInnerSizePercent" ),	// +0x3c4
	DEFINE_KEYFIELD( m_tColorInner, FIELD_COLOR32, "ColorInner" ),	// +0x3c8
	DEFINE_KEYFIELD( m_tColorOuter, FIELD_COLOR32, "ColorOuter" ),	// +0x3cc
	DEFINE_KEYFIELD( m_tColorRays, FIELD_COLOR32, "ColorRays" ),	// +0x3d0
	DEFINE_KEYFIELD( m_bUseToneMapRays, FIELD_BOOLEAN, "m_bUseToneMapRays" ),	// +0x3d4
	DEFINE_FIELD( lightName, FIELD_STRING ),	// +0x3f0
	DEFINE_INPUTFUNC( FIELD_VOID, "TurnOnGodRays", InputTurnOnGodRays ),
	DEFINE_INPUTFUNC( FIELD_VOID, "TurnOffGodRays", InputTurnOffGodRays ),
	DEFINE_FUNCTION( ThinkGodRays ),
END_DATADESC()

void CC_NewLight_Picker_selection_clear()
{
	selectedNewLight = NULL;
}

void CC_NewLight_Picker_print_Selection()
{
	if ( selectedNewLight )
	{
		string_t szType = MAKE_STRING( "NULL" );
		if ( selectedNewLight->ClassMatches( "newlight_point" ) )
			szType = MAKE_STRING( "New Point Light" );
		if ( selectedNewLight->ClassMatches( "newlight_spot" ) )
			szType = MAKE_STRING( "New Spot Light" );

		Vector vecOrigin = selectedNewLight->GetAbsOrigin();
		Msg( "LightEditor>> Selected Light Type - %s  \n  Name - %s \n Position - %g %g %g", STRING( szType ), STRING( selectedNewLight->GetEntityName() ),
			vecOrigin.x, vecOrigin.y, vecOrigin.z );
	}
	else
	{
		Msg( "LightEditor>> Selected Light - NONE" );
	}
}

static ConCommand le_editor_selection_clear( "le_editor_selection_clear", CC_NewLight_Picker_selection_clear, "Clears Light Selection", FCVAR_CHEAT );

static ConCommand le_editor_print_selected_light_details( "le_editor_print_selected_light_details", CC_NewLight_Picker_print_Selection, "print the details of selected light", FCVAR_CHEAT );

ConVar le_light_Pos( "le_light_Pos", "0 0 0", 0 );

ConVar le_light_Range( "le_light_Range", "1000", 0 );

ConVar le_light_ColAmbient( "le_light_ColAmbient", "0 0 0", 0 );

ConVar le_light_Col( "le_light_Col", "255 255 255", 0 );

ConVar le_light_Intensity( "le_light_Intensity", "5000", 0 );

ConVar le_light_SpecMul( "le_light_SpecMul", "1", 0 );

ConVar le_light_lightstyle( "le_light_lightstyle", "1", 0, "", true, 0.0f, true, 12.0f );

ConVar le_light_dir_override( "le_light_dir_override", "0", 0 );

ConVar le_light_dir( "le_light_dir", "1 0 0", 0 );

ConVar le_light_angles( "le_light_angles", "0 0 0", 0 );

ConVar le_light_innerangle( "le_light_innerangle", "30", 0 );

ConVar le_light_outerangle( "le_light_outerangle", "60", 0 );

ConVar le_light_anglefalloff( "le_light_anglefalloff", "2", 0 );

ConVar le_light_shadow_bias_depth( "le_light_shadow_biasdepth", "0.0002", 0 );

ConVar le_light_shadow_bias_slope( "le_light_shadow_bias_slope", "0.2", 0 );

ConVar le_light_shadow_bias_normal( "le_light_shadow_bias_normal", "1", 0 );

ConVar le_light_shadow_nearZ( "le_light_shadow_nearZ", "1", 0 );

ConVar le_gr_density( "le_gr_density", "1.0", 0, "Controls the length of rays/volumetric shadows. 1.0 should work in 99% cases. Good value range is 0.5 to 1.5" );

ConVar le_gr_weight( "le_gr_weight", "1.0", 0, "Controls the intensity of volumetric shadow. Blocking of rays by geometry. good values 0.1 - 10.0" );

ConVar le_gr_exposure( "le_gr_exposure", "2.0", 0, "Controls the intensity of Rays 2.0 is a good start. Good values are 1.0 - 10.0" );

ConVar le_gr_distfactor( "le_gr_distfactor", "1.0", 0, "Controls the falloff of rays / length. 1.0f is a good starting value increase or decrease in the increments of 0.1. 0.0 will make the rays dissappear only disk will be rendererd." );

ConVar le_gr_radius( "le_gr_radius", "0.02", 0, "Radius of Disk/circle of sun in texturespace. 1.0 will be full screen 0.5 is half screen etc" );

ConVar le_gr_col_inner( "le_gr_col_inner", "255 255 255 255", 0 );

ConVar le_gr_col_rays( "le_gr_col_rays", "132 255 200", 0 );

ConVar le_gr_godray_type( "le_gr_godray_type", "0", 0 );

ConVar le_gr_radius_inner_perc( "le_gr_radius_inner_perc", "1.0", 0 );

ConVar le_gr_col_outer( "le_gr_col_outer", "132 255 200", 0 );

ConVar le_gr_ell_FR_constA( "le_gr_ell_FR_constA", "0.9", 0 );

ConVar le_gr_ell_FR_constB( "le_gr_ell_FR_constB", "0.1", 0 );

ConVar le_gr_ell_SR_constA( "le_gr_ell_SR_constA", "0.9", 0 );

ConVar le_gr_ell_SR_constB( "le_gr_ell_SR_constB", "0.1", 0 );

ConVar le_gr_ell_RRF_constA( "le_gr_ell_RRF_constA", "0.9", 0 );

ConVar le_gr_ell_RRF_constB( "le_gr_ell_RRF_constB", "0.1", 0 );

ConVar le_gr_ell_rotspeed( "le_gr_ell_rotspeed", "3.14", 0 );

ConVar le_gr_ell_rot_pattern( "le_gr_ell_rot_pattern", "10.0", 0 );

ConVar le_gr_worldspace_enable( "le_gr_worldspace_enable", "0", 0 );

ConVar le_gr_alpha_disk_inner( "le_gr_alpha_disk_inner", "1.0", 0 );

ConVar le_gr_alpha_disk_outer( "le_gr_alpha_disk_outer", "1.0", 0 );

ConVar le_gr_tonemap_rays( "le_gr_tonemap_rays", "1", 0 );

ConVar le_gr_tonemap_disk( "le_gr_tonemap_disk", "1", 0 );

CNewLightDir	*CNewLightDir::m_pLightEnvProxy = NULL;
bool			CNewLightDir::m_bEnvLightDataValid = false;
color32			CNewLightDir::m_EnvLightColor;
int				CNewLightDir::m_EnvLightColorScale = 0;
float			CNewLightDir::m_flEnvLightShadowPitch = 0;
QAngle			CNewLightDir::m_EnvLightShadowAngles;

CNewLightDir::CNewLightDir()
	: m_fPushbackDist( 0.0f )
{
	m_bLightEnv = true;
	m_bEnableGodRays = false;
	m_fDensity = 1.0f;
	m_fWeight = 1.0f;
	m_fDecay = 1.0f;
	m_fExposure = 2.5f;
	m_fDistFactor = 1.0f;
	m_fDiskRadius = 0.02f;
	m_fDiskInnerSizePercent = 0.8f;
	{ color32 c = { 255, 255, 255, 255 }; m_tColorInner = c; }
	{ color32 c = { 255, 255, 255, 255 }; m_tColorOuter = c; }
	{ color32 c = { 255, 255, 255, 255 }; m_tColorRays = c; }
	m_bUseToneMapRays = true;
	m_bBoundsReady = false;
	m_vecBounds_Min = Vector( 0, 0, 0 );
	m_vecBounds_Max = Vector( 0, 0, 0 );
	m_pTargetSettings = NULL;
	m_flTransitionStart = 0;
	m_flTransitionFraction = 0;
	lightName = MAKE_STRING( "Unnamed CNewLightDir" );
}

CNewLightDir::~CNewLightDir()
{
	if ( m_bLightEnv )
		m_pLightEnvProxy = NULL;
}

int CNewLightDir::ShouldTransmit( const CCheckTransmitInfo *pInfo )
{
	return FL_EDICT_ALWAYS;
}

bool CNewLightDir::KeyValue( const char *szKeyName, const char *szValue )
{
	return BaseClass::KeyValue( szKeyName, szValue );
}

void CNewLightDir::Spawn()
{
	BaseClass::Spawn();
	AddEFlags( EFL_FORCE_CHECK_TRANSMIT );
	SetSolid( SOLID_NONE );

	if ( m_pLightEnvProxy != NULL )
	{
		Error( "More than 1 CSM / light_env proxy not allowed. \n" );
	}
	else if ( m_bLightEnv )
	{
		m_pLightEnvProxy = this;
		if ( m_bEnvLightDataValid )
			UpdateLightEnv();
	}

	CWorld *pWorld = dynamic_cast< CWorld * >( CBaseEntity::Instance( INDEXENT( 0 ) ) );
	if ( pWorld )
	{
		Vector vecMins, vecMaxs;
		pWorld->GetWorldBounds( vecMins, vecMaxs );
		Msg( "<<----WORLDBOUNDS---->> %g %g %g -- %g %g %g \n", vecMins.x, vecMins.y, vecMins.z, vecMaxs.x, vecMaxs.y, vecMaxs.z );
		m_vecBounds_Min = vecMins;
		m_vecBounds_Max = vecMaxs;
#ifdef _MSC_VER
		m_bBoundsReady = true;
#else
		if ( !m_bBoundsReady )
			m_bBoundsReady.GetForModify() = true;
#endif
	}

	lightName = GetEntityName();
	SetThink( &CNewLightDir::ThinkGodRays );
}

void CNewLightDir::TurnOnGodRays()
{
#ifdef _MSC_VER
	m_bEnableGodRays = true;
#else
	if ( !m_bEnableGodRays )
		m_bEnableGodRays.GetForModify() = true;
#endif
}

void CNewLightDir::TurnOffGodRays()
{
	m_bEnableGodRays = false;
}

void CNewLightDir::InputTurnOnGodRays( inputdata_t &inputdata )
{
	TurnOnGodRays();
}

void CNewLightDir::InputTurnOffGodRays( inputdata_t &inputdata )
{
	TurnOffGodRays();
}

void CNewLightDir::UpdateLightEnv()
{
	if ( !m_bLightEnv )
		return;

	QAngle angles( m_flEnvLightShadowPitch, m_EnvLightShadowAngles.y, 0 );
	Vector vecDir;
	AngleVectors( angles, &vecDir );
	SetAbsAngles( angles );
}

void CNewLightDir::SetEnvLightCol( int r, int g, int b, int scale )
{
	m_EnvLightColor.r = r;
	m_EnvLightColor.g = g;
	m_EnvLightColor.b = b;
	m_EnvLightColorScale = scale;
	m_bEnvLightDataValid = true;
	if ( m_pLightEnvProxy )
		m_pLightEnvProxy->UpdateLightEnv();
}

void CNewLightDir::SetEnvLightPitch( float flPitch )
{
	m_flEnvLightShadowPitch = flPitch;
	m_bEnvLightDataValid = true;
	if ( m_pLightEnvProxy )
		m_pLightEnvProxy->UpdateLightEnv();
}

void CNewLightDir::SetEnvLightAngles( QAngle angles )
{
	m_EnvLightShadowAngles = angles;
	m_bEnvLightDataValid = true;
	if ( m_pLightEnvProxy )
		m_pLightEnvProxy->UpdateLightEnv();
}

void CNewLightDir::ChangeSettingsGodRays( CGodRaysSettings *pSettings )
{
	if ( !m_pTargetSettings )
		SetNextThink( gpGlobals->curtime );

	m_StartSettings.SetUpFromLight( this );
	m_pTargetSettings = pSettings;
	m_flTransitionStart = gpGlobals->curtime;
	m_flTransitionFraction = 0;
}

void CNewLightDir::ThinkGodRays()
{
	if ( !m_pTargetSettings )
		return;

	float flElapsed = gpGlobals->curtime - m_flTransitionStart;
	m_flTransitionFraction = powf( flElapsed / m_pTargetSettings->m_fTimeToChangeInSec, nr_light_settings_transition_exp.GetFloat() );
	m_StartSettings.ChangeDir( this, &m_pTargetSettings->mySettings, m_flTransitionFraction );
	if ( m_flTransitionFraction > 1.0f )
	{
		m_pTargetSettings = NULL;
		m_flTransitionStart = 0;
		return;
	}
	SetNextThink( gpGlobals->curtime + 0.016f );
}

//-----------------------------------------------------------------------------
// Transition snapshots
//-----------------------------------------------------------------------------
void chLightsSettings_t::SetUpFromLight( CNewLightPoint *pLight )
{
	m_bEnabled = pLight->m_bEnabled;
	m_tColorAmbient = pLight->m_tColorAmbient;
	m_tColor = pLight->m_tColor;
	m_iStyle = pLight->m_iStyle;
	m_fIntensity = pLight->m_fIntensity;
	m_fSpecMultiplier = pLight->m_fSpecMultiplier;
	m_fRange = pLight->m_fRange;
}

void chLightsSettings_t::SetUpFromLight( CNewLightSpot *pLight )
{
	m_bEnabled = pLight->m_bEnabled;
	m_tColorAmbient = pLight->m_tColorAmbient;
	m_tColor = pLight->m_tColor;
	m_iStyle = pLight->m_iStyle;
	m_fIntensity = pLight->m_fIntensity;
	m_fSpecMultiplier = pLight->m_fSpecMultiplier;
	m_fRange = pLight->m_fRange;
	phi = pLight->phi;
	theta = pLight->theta;
	angularFallOff = pLight->angularFallOff;
}

void chLightsSettings_t::Change( CNewLightPoint *pLight, chLightsSettings_t *pTarget, float flFraction )
{
#ifdef _MSC_VER
	if ( flFraction > 1.0f )
		flFraction = 1.0f;
#else
	flFraction = MIN( flFraction, 1.0f );
#endif
	if ( flFraction > 0.999f )
	{
		if ( pLight->m_bEnabled != pTarget->m_bEnabled )
			pLight->m_bEnabled.GetForModify() = pTarget->m_bEnabled;
		pLight->m_iStyle = Lerp( flFraction, m_iStyle, pTarget->m_iStyle );
	}

	pLight->m_tColorAmbient.SetR( Lerp( flFraction, (float)m_tColorAmbient.r, (float)pTarget->m_tColorAmbient.r ) );
	pLight->m_tColorAmbient.SetG( Lerp( flFraction, (float)m_tColorAmbient.g, (float)pTarget->m_tColorAmbient.g ) );
	pLight->m_tColorAmbient.SetB( Lerp( flFraction, (float)m_tColorAmbient.b, (float)pTarget->m_tColorAmbient.b ) );
	pLight->m_tColor.SetR( Lerp( flFraction, (float)m_tColor.r, (float)pTarget->m_tColor.r ) );
	pLight->m_tColor.SetG( Lerp( flFraction, (float)m_tColor.g, (float)pTarget->m_tColor.g ) );
	pLight->m_tColor.SetB( Lerp( flFraction, (float)m_tColor.b, (float)pTarget->m_tColor.b ) );
	pLight->m_fIntensity = Lerp( flFraction, m_fIntensity, pTarget->m_fIntensity );
	pLight->m_fSpecMultiplier = Lerp( flFraction, m_fSpecMultiplier, pTarget->m_fSpecMultiplier );
	pLight->m_fRange = Lerp( flFraction, m_fRange, pTarget->m_fRange );
}

void chLightsSettings_t::Change( CNewLightSpot *pLight, chLightsSettings_t *pTarget, float flFraction )
{
#ifdef _MSC_VER
	if ( flFraction > 1.0f )
		flFraction = 1.0f;
#else
	flFraction = MIN( flFraction, 1.0f );
#endif
	if ( flFraction > 0.999f )
	{
		if ( pLight->m_bEnabled != pTarget->m_bEnabled )
			pLight->m_bEnabled.GetForModify() = pTarget->m_bEnabled;
		pLight->m_iStyle = Lerp( flFraction, m_iStyle, pTarget->m_iStyle );
	}

	pLight->m_tColorAmbient.SetR( Lerp( flFraction, (float)m_tColorAmbient.r, (float)pTarget->m_tColorAmbient.r ) );
	pLight->m_tColorAmbient.SetG( Lerp( flFraction, (float)m_tColorAmbient.g, (float)pTarget->m_tColorAmbient.g ) );
	pLight->m_tColorAmbient.SetB( Lerp( flFraction, (float)m_tColorAmbient.b, (float)pTarget->m_tColorAmbient.b ) );
	pLight->m_tColor.SetR( Lerp( flFraction, (float)m_tColor.r, (float)pTarget->m_tColor.r ) );
	pLight->m_tColor.SetG( Lerp( flFraction, (float)m_tColor.g, (float)pTarget->m_tColor.g ) );
	pLight->m_tColor.SetB( Lerp( flFraction, (float)m_tColor.b, (float)pTarget->m_tColor.b ) );
	pLight->m_fIntensity = Lerp( flFraction, m_fIntensity, pTarget->m_fIntensity );
	pLight->m_fSpecMultiplier = Lerp( flFraction, m_fSpecMultiplier, pTarget->m_fSpecMultiplier );
	pLight->m_fRange = Lerp( flFraction, m_fRange, pTarget->m_fRange );
	pLight->phi = Lerp( flFraction, phi, pTarget->phi );
	pLight->theta = Lerp( flFraction, theta, pTarget->theta );
	pLight->angularFallOff = Lerp( flFraction, angularFallOff, pTarget->angularFallOff );
}

void GodRaysSettings_t::SetUpFromLight( CNewLightDir *pLight )
{
	m_bEnableGodRays = pLight->m_bEnableGodRays;
	m_fDensity = pLight->m_fDensity;
	m_fWeight = pLight->m_fWeight;
	m_fDecay = pLight->m_fDecay;
	m_fExposure = pLight->m_fExposure;
	m_fDistFactor = pLight->m_fDistFactor;
	m_fDiskRadius = pLight->m_fDiskRadius;
	m_fDiskInnerSizePercent = pLight->m_fDiskInnerSizePercent;
	m_tColorInner = pLight->m_tColorInner;
	m_tColorOuter = pLight->m_tColorOuter;
	m_tColorRays = pLight->m_tColorRays;
}

void GodRaysSettings_t::SetUpFromLight( CNewLightPoint *pLight )
{
	m_bEnableGodRays = pLight->m_bEnableGodRays;
	m_fDensity = pLight->m_fDensity;
	m_fWeight = pLight->m_fWeight;
	m_fDecay = pLight->m_fDecay;
	m_fExposure = pLight->m_fExposure;
	m_fDistFactor = pLight->m_fDistFactor;
	m_fDiskRadius = pLight->m_fDiskRadius;
	m_tColorInner = pLight->m_tColorInner;
	m_tColorRays = pLight->m_tColorRays;
}

void GodRaysSettings_t::ChangeDir( CNewLightDir *pLight, GodRaysSettings_t *pTarget, float flFraction )
{
#ifdef _MSC_VER
	if ( flFraction > 1.0f )
		flFraction = 1.0f;
#else
	flFraction = MIN( flFraction, 1.0f );
#endif
	if ( flFraction > 0.999f )
		pLight->m_bEnableGodRays = pTarget->m_bEnableGodRays;

	pLight->m_fDensity = Lerp( flFraction, m_fDensity, pTarget->m_fDensity );
	pLight->m_fWeight = Lerp( flFraction, m_fWeight, pTarget->m_fWeight );
	pLight->m_fDecay = Lerp( flFraction, m_fDecay, pTarget->m_fDecay );
	pLight->m_fExposure = Lerp( flFraction, m_fExposure, pTarget->m_fExposure );
	pLight->m_fDistFactor = Lerp( flFraction, m_fDistFactor, pTarget->m_fDistFactor );
	pLight->m_fDiskRadius = Lerp( flFraction, m_fDiskRadius, pTarget->m_fDiskRadius );
	pLight->m_fDiskInnerSizePercent = Lerp( flFraction, m_fDiskInnerSizePercent, pTarget->m_fDiskInnerSizePercent );
	pLight->m_tColorInner.SetR( Lerp( flFraction, (float)m_tColorInner.r, (float)pTarget->m_tColorInner.r ) );
	pLight->m_tColorInner.SetG( Lerp( flFraction, (float)m_tColorInner.g, (float)pTarget->m_tColorInner.g ) );
	pLight->m_tColorInner.SetB( Lerp( flFraction, (float)m_tColorInner.b, (float)pTarget->m_tColorInner.b ) );
	pLight->m_tColorOuter.SetR( Lerp( flFraction, (float)m_tColorOuter.r, (float)pTarget->m_tColorOuter.r ) );
	pLight->m_tColorOuter.SetG( Lerp( flFraction, (float)m_tColorOuter.g, (float)pTarget->m_tColorOuter.g ) );
	pLight->m_tColorOuter.SetB( Lerp( flFraction, (float)m_tColorOuter.b, (float)pTarget->m_tColorOuter.b ) );
	pLight->m_tColorRays.SetR( Lerp( flFraction, (float)m_tColorRays.r, (float)pTarget->m_tColorRays.r ) );
	pLight->m_tColorRays.SetG( Lerp( flFraction, (float)m_tColorRays.g, (float)pTarget->m_tColorRays.g ) );
	pLight->m_tColorRays.SetB( Lerp( flFraction, (float)m_tColorRays.b, (float)pTarget->m_tColorRays.b ) );
}

void GodRaysSettings_t::ChangePoint( CNewLightPoint *pLight, GodRaysSettings_t *pTarget, float flFraction )
{
#ifdef _MSC_VER
	if ( flFraction > 1.0f )
		flFraction = 1.0f;
#else
	flFraction = MIN( flFraction, 1.0f );
#endif
	if ( flFraction > 0.999f )
	{
		if ( pLight->m_bEnableGodRays != pTarget->m_bEnableGodRays )
			pLight->m_bEnableGodRays.GetForModify() = pTarget->m_bEnableGodRays;
	}

	pLight->m_fDensity = Lerp( flFraction, m_fDensity, pTarget->m_fDensity );
	pLight->m_fWeight = Lerp( flFraction, m_fWeight, pTarget->m_fWeight );
	pLight->m_fDecay = Lerp( flFraction, m_fDecay, pTarget->m_fDecay );
	pLight->m_fExposure = Lerp( flFraction, m_fExposure, pTarget->m_fExposure );
	pLight->m_fDistFactor = Lerp( flFraction, m_fDistFactor, pTarget->m_fDistFactor );
	pLight->m_fDiskRadius = Lerp( flFraction, m_fDiskRadius, pTarget->m_fDiskRadius );
	pLight->m_tColorInner.SetR( Lerp( flFraction, (float)m_tColorInner.r, (float)pTarget->m_tColorInner.r ) );
	pLight->m_tColorInner.SetG( Lerp( flFraction, (float)m_tColorInner.g, (float)pTarget->m_tColorInner.g ) );
	pLight->m_tColorInner.SetB( Lerp( flFraction, (float)m_tColorInner.b, (float)pTarget->m_tColorInner.b ) );
	pLight->m_tColorInner.SetA( Lerp( flFraction, (float)m_tColorInner.a, (float)pTarget->m_tColorInner.a ) );
	pLight->m_tColorRays.SetR( Lerp( flFraction, (float)m_tColorRays.r, (float)pTarget->m_tColorRays.r ) );
	pLight->m_tColorRays.SetG( Lerp( flFraction, (float)m_tColorRays.g, (float)pTarget->m_tColorRays.g ) );
	pLight->m_tColorRays.SetB( Lerp( flFraction, (float)m_tColorRays.b, (float)pTarget->m_tColorRays.b ) );
	pLight->m_tColorRays.SetA( Lerp( flFraction, (float)m_tColorRays.a, (float)pTarget->m_tColorRays.a ) );
}

//-----------------------------------------------------------------------------
// CNewLightPoint
//-----------------------------------------------------------------------------
LINK_ENTITY_TO_CLASS( newlight_point, CNewLightPoint );	// sizeof 1184

IMPLEMENT_SERVERCLASS_ST( CNewLightPoint, DT_NewLightPoint )
	SendPropBool( SENDINFO( m_bLEditorSelected ) ),	// +0x3e4
	SendPropBool( SENDINFO( m_bEnabled ) ),	// +0x3e5
	SendPropInt( SENDINFO( m_iStyle ) ),	// +0x3e8
	SendPropInt( SENDINFO( m_tColorAmbient ), 32, SPROP_UNSIGNED, SendProxy_Color32ToInt32 ),	// +0x3ec
	SendPropInt( SENDINFO( m_tColor ), 32, SPROP_UNSIGNED, SendProxy_Color32ToInt32 ),	// +0x3f0
	SendPropFloat( SENDINFO( m_fIntensity ), 0, SPROP_NOSCALE ),	// +0x3f4
	SendPropFloat( SENDINFO( m_fSpecMultiplier ), 0, SPROP_NOSCALE ),	// +0x3f8
	SendPropFloat( SENDINFO( m_fRange ), 0, SPROP_NOSCALE ),	// +0x3fc
	SendPropInt( SENDINFO( m_tLightType ) ),	// +0x400
	SendPropBool( SENDINFO( m_bHasShadow ) ),	// +0x404
	SendPropInt( SENDINFO( m_tShadowLod ) ),	// +0x408
	SendPropFloat( SENDINFO( m_fShadowRadius ), 0, SPROP_NOSCALE ),	// +0x40c
	SendPropBool( SENDINFO( m_bShadowFaceX ) ),	// +0x410
	SendPropBool( SENDINFO( m_bShadowFaceX_Minus ) ),	// +0x411
	SendPropBool( SENDINFO( m_bShadowFaceY ) ),	// +0x412
	SendPropBool( SENDINFO( m_bShadowFaceY_Minus ) ),	// +0x413
	SendPropBool( SENDINFO( m_bShadowFaceZ ) ),	// +0x414
	SendPropBool( SENDINFO( m_bShadowFaceZ_Minus ) ),	// +0x415
	SendPropFloat( SENDINFO( m_fNearZ ), 0, SPROP_NOSCALE ),	// +0x418
	SendPropFloat( SENDINFO( m_fDepthBias ), 0, SPROP_NOSCALE ),	// +0x41c
	SendPropFloat( SENDINFO( m_fSlopeDepthBias ), 0, SPROP_NOSCALE ),	// +0x420
	SendPropFloat( SENDINFO( m_fNormalBias ), 0, SPROP_NOSCALE ),	// +0x424
	SendPropBool( SENDINFO( bTexLight ) ),	// +0x428
	SendPropStringT( SENDINFO( texName ) ),	// +0x42c
	SendPropBool( SENDINFO( m_bNegLight ) ),	// +0x430
	SendPropInt( SENDINFO( m_bLightnGodRayMode ) ),	// +0x434
	SendPropBool( SENDINFO( m_bEnableGodRays ) ),	// +0x438
	SendPropFloat( SENDINFO( m_fDensity ), 0, SPROP_NOSCALE ),	// +0x43c
	SendPropFloat( SENDINFO( m_fWeight ), 0, SPROP_NOSCALE ),	// +0x440
	SendPropFloat( SENDINFO( m_fDecay ), 0, SPROP_NOSCALE ),	// +0x444
	SendPropFloat( SENDINFO( m_fExposure ), 0, SPROP_NOSCALE ),	// +0x448
	SendPropFloat( SENDINFO( m_fDistFactor ), 0, SPROP_NOSCALE ),	// +0x44c
	SendPropFloat( SENDINFO( m_fDiskRadius ), 0, SPROP_NOSCALE ),	// +0x454
	SendPropInt( SENDINFO( m_tColorInner ), 32, SPROP_UNSIGNED, SendProxy_Color32ToInt32 ),	// +0x450
	SendPropInt( SENDINFO( m_tColorRays ), 32, SPROP_UNSIGNED, SendProxy_Color32ToInt32 ),	// +0x458
	SendPropInt( SENDINFO( m_nGodRaysType ) ),	// +0x45c
	SendPropFloat( SENDINFO( m_fDiskInnerSizePercent ), 0, SPROP_NOSCALE ),	// +0x460
	SendPropInt( SENDINFO( m_tColorOuter ), 32, SPROP_UNSIGNED, SendProxy_Color32ToInt32 ),	// +0x464
	SendPropFloat( SENDINFO( m_fEll_FR_ConstA ), 0, SPROP_NOSCALE ),	// +0x468
	SendPropFloat( SENDINFO( m_fEll_FR_ConstB ), 0, SPROP_NOSCALE ),	// +0x46c
	SendPropFloat( SENDINFO( m_fEll_SR_ConstA ), 0, SPROP_NOSCALE ),	// +0x470
	SendPropFloat( SENDINFO( m_fEll_SR_ConstB ), 0, SPROP_NOSCALE ),	// +0x474
	SendPropFloat( SENDINFO( m_fEll_RRF_ConstA ), 0, SPROP_NOSCALE ),	// +0x478
	SendPropFloat( SENDINFO( m_fEll_RRF_ConstB ), 0, SPROP_NOSCALE ),	// +0x47c
	SendPropFloat( SENDINFO( m_fRotSpeed ), 0, SPROP_NOSCALE ),	// +0x480
	SendPropFloat( SENDINFO( m_fRotPatternFreq ), 0, SPROP_NOSCALE ),	// +0x484
	SendPropBool( SENDINFO( m_bEnableWorldSpace ) ),	// +0x488
	SendPropFloat( SENDINFO( m_fAlphaDiskInner ), 0, SPROP_NOSCALE ),	// +0x48c
	SendPropFloat( SENDINFO( m_fAlphaDiskOuter ), 0, SPROP_NOSCALE ),	// +0x490
	SendPropBool( SENDINFO( m_bUseToneMapRays ) ),	// +0x494
	SendPropBool( SENDINFO( m_bUseToneMapDisk ) ),	// +0x495
	SendPropStringT( SENDINFO( lightName ) ),	// +0x498
	SendPropBool( SENDINFO( m_bSRO_Brush ) ),	// +0x49c
	SendPropBool( SENDINFO( m_bSRO_StaticProp ) ),	// +0x49d
	SendPropBool( SENDINFO( m_bSRO_DynProps ) ),	// +0x49e
	SendPropBool( SENDINFO( m_bSRO_Trans ) ),	// +0x49f
END_SEND_TABLE()

BEGIN_DATADESC( CNewLightPoint )	// base CBaseEntity
	DEFINE_KEYFIELD( m_bEnabled, FIELD_BOOLEAN, "Enabled" ),	// +0x3e5
	DEFINE_KEYFIELD( m_iStyle, FIELD_INTEGER, "style" ),	// +0x3e8
	DEFINE_KEYFIELD( m_tColorAmbient, FIELD_COLOR32, "LightColorAmbient" ),	// +0x3ec
	DEFINE_KEYFIELD( m_tColor, FIELD_COLOR32, "LightColor" ),	// +0x3f0
	DEFINE_KEYFIELD( m_fIntensity, FIELD_FLOAT, "Intensity" ),	// +0x3f4
	DEFINE_KEYFIELD( m_fSpecMultiplier, FIELD_FLOAT, "SpecMultiplier" ),	// +0x3f8
	DEFINE_KEYFIELD( m_fRange, FIELD_FLOAT, "Range" ),	// +0x3fc
	DEFINE_KEYFIELD( m_tLightType, FIELD_INTEGER, "LightType" ),	// +0x400
	DEFINE_KEYFIELD( m_bHasShadow, FIELD_BOOLEAN, "HasShadow" ),	// +0x404
	DEFINE_KEYFIELD( m_tShadowLod, FIELD_INTEGER, "ShadowLod" ),	// +0x408
	DEFINE_KEYFIELD( m_fShadowRadius, FIELD_FLOAT, "ShadowRadius" ),	// +0x40c
	DEFINE_KEYFIELD( m_bShadowFaceX, FIELD_BOOLEAN, "ShadowFaceX" ),	// +0x410
	DEFINE_KEYFIELD( m_bShadowFaceX_Minus, FIELD_BOOLEAN, "ShadowFaceX_Minus" ),	// +0x411
	DEFINE_KEYFIELD( m_bShadowFaceY, FIELD_BOOLEAN, "ShadowFaceY" ),	// +0x412
	DEFINE_KEYFIELD( m_bShadowFaceY_Minus, FIELD_BOOLEAN, "ShadowFaceY_Minus" ),	// +0x413
	DEFINE_KEYFIELD( m_bShadowFaceZ, FIELD_BOOLEAN, "ShadowFaceZ" ),	// +0x414
	DEFINE_KEYFIELD( m_bShadowFaceZ_Minus, FIELD_BOOLEAN, "ShadowFaceZ_Minus" ),	// +0x415
	DEFINE_KEYFIELD( m_fNearZ, FIELD_FLOAT, "NearZ" ),	// +0x418
	DEFINE_KEYFIELD( m_fDepthBias, FIELD_FLOAT, "DepthBias" ),	// +0x41c
	DEFINE_KEYFIELD( m_fSlopeDepthBias, FIELD_FLOAT, "SlopeDepthBias" ),	// +0x420
	DEFINE_KEYFIELD( m_fNormalBias, FIELD_FLOAT, "NormalBias" ),	// +0x424
	DEFINE_KEYFIELD( bTexLight, FIELD_BOOLEAN, "bTexLight" ),	// +0x428
	DEFINE_KEYFIELD( texName, FIELD_STRING, "texName" ),	// +0x42c
	DEFINE_KEYFIELD( m_bNegLight, FIELD_BOOLEAN, "bNegLight" ),	// +0x430
	DEFINE_KEYFIELD( m_bLightnGodRayMode, FIELD_INTEGER, "LightnGodRayMode" ),	// +0x434
	DEFINE_KEYFIELD( m_bEnableGodRays, FIELD_BOOLEAN, "EnableGodRays" ),	// +0x438
	DEFINE_KEYFIELD( m_fDensity, FIELD_FLOAT, "Density" ),	// +0x43c
	DEFINE_KEYFIELD( m_fWeight, FIELD_FLOAT, "Weight" ),	// +0x440
	DEFINE_KEYFIELD( m_fDecay, FIELD_FLOAT, "Decay" ),	// +0x444
	DEFINE_KEYFIELD( m_fExposure, FIELD_FLOAT, "Exposure" ),	// +0x448
	DEFINE_KEYFIELD( m_fDistFactor, FIELD_FLOAT, "DistFactor" ),	// +0x44c
	DEFINE_KEYFIELD( m_fDiskRadius, FIELD_FLOAT, "DiskRadius" ),	// +0x454
	DEFINE_KEYFIELD( m_tColorInner, FIELD_COLOR32, "ColorInner" ),	// +0x450
	DEFINE_KEYFIELD( m_tColorRays, FIELD_COLOR32, "ColorRays" ),	// +0x458
	DEFINE_KEYFIELD( m_nGodRaysType, FIELD_INTEGER, "GodRaysType" ),	// +0x45c
	DEFINE_KEYFIELD( m_fDiskInnerSizePercent, FIELD_FLOAT, "DiskInnerSizePercent" ),	// +0x460
	DEFINE_KEYFIELD( m_tColorOuter, FIELD_COLOR32, "ColorOuter" ),	// +0x464
	DEFINE_KEYFIELD( m_fEll_FR_ConstA, FIELD_FLOAT, "Ell_FR_ConstA" ),	// +0x468
	DEFINE_KEYFIELD( m_fEll_FR_ConstB, FIELD_FLOAT, "Ell_FR_ConstB" ),	// +0x46c
	DEFINE_KEYFIELD( m_fEll_SR_ConstA, FIELD_FLOAT, "Ell_SR_ConstA" ),	// +0x470
	DEFINE_KEYFIELD( m_fEll_SR_ConstB, FIELD_FLOAT, "Ell_SR_ConstB" ),	// +0x474
	DEFINE_KEYFIELD( m_fEll_RRF_ConstA, FIELD_FLOAT, "Ell_RRF_ConstA" ),	// +0x478
	DEFINE_KEYFIELD( m_fEll_RRF_ConstB, FIELD_FLOAT, "Ell_RRF_ConstB" ),	// +0x47c
	DEFINE_KEYFIELD( m_fRotSpeed, FIELD_FLOAT, "RotSpeed" ),	// +0x480
	DEFINE_KEYFIELD( m_fRotPatternFreq, FIELD_FLOAT, "RotPatternFreq" ),	// +0x484
	DEFINE_KEYFIELD( m_bEnableWorldSpace, FIELD_BOOLEAN, "m_bEnableWorldSpace" ),	// +0x488
	DEFINE_KEYFIELD( m_fAlphaDiskInner, FIELD_FLOAT, "m_fAlphaDiskInner" ),	// +0x48c
	DEFINE_KEYFIELD( m_fAlphaDiskOuter, FIELD_FLOAT, "m_fAlphaDiskOuter" ),	// +0x490
	DEFINE_KEYFIELD( m_bUseToneMapRays, FIELD_BOOLEAN, "m_bUseToneMapRays" ),	// +0x494
	DEFINE_KEYFIELD( m_bUseToneMapDisk, FIELD_BOOLEAN, "m_bUseToneMapDisk" ),	// +0x495
	DEFINE_FIELD( lightName, FIELD_STRING ),	// +0x498
	DEFINE_KEYFIELD( m_bSRO_Brush, FIELD_BOOLEAN, "m_bSRO_Brush" ),	// +0x49c
	DEFINE_KEYFIELD( m_bSRO_StaticProp, FIELD_BOOLEAN, "m_bSRO_StaticProp" ),	// +0x49d
	DEFINE_KEYFIELD( m_bSRO_DynProps, FIELD_BOOLEAN, "m_bSRO_DynProps" ),	// +0x49e
	DEFINE_KEYFIELD( m_bSRO_Trans, FIELD_BOOLEAN, "m_bSRO_Trans" ),	// +0x49f
	DEFINE_INPUTFUNC( FIELD_VOID, "Toggle", InputToggle ),
	DEFINE_INPUTFUNC( FIELD_VOID, "TurnOn", InputTurnOn ),
	DEFINE_INPUTFUNC( FIELD_VOID, "TurnOff", InputTurnOff ),
	DEFINE_INPUTFUNC( FIELD_VOID, "TurnOnGodRays", InputTurnOnGodRays ),
	DEFINE_INPUTFUNC( FIELD_VOID, "TurnOffGodRays", InputTurnOffGodRays ),
	DEFINE_INPUTFUNC( FIELD_FLOAT, "SetIntensityForLight", InputSetIntensityForLight ),
	DEFINE_INPUTFUNC( FIELD_COLOR32, "SetColorLight", InputSetColor ),
	DEFINE_FUNCTION( ThinkLight ),
END_DATADESC()

CNewLightPoint::CNewLightPoint()
	: m_bThinking( false )
	, m_bLEditorSelected( false )
	, m_bEnabled( true )
	, m_fIntensity( 5000.0f )
	, m_fSpecMultiplier( 1.0f )
	, m_fRange( 100.0f )
	, m_tLightType( 0 )
	, m_bHasShadow( false )
	, m_tShadowLod( 0 )
	, m_fShadowRadius( -1.0f )
	, m_bShadowFaceX( true )
	, m_bShadowFaceX_Minus( true )
	, m_bShadowFaceY( true )
	, m_bShadowFaceY_Minus( true )
	, m_bShadowFaceZ( true )
	, m_bShadowFaceZ_Minus( true )
{
	color32 col = { 255, 255, 255, 1 };
	m_tColor = col;
	m_fNearZ = 10.0f;
	m_fDepthBias = 0.0002f;
	m_fSlopeDepthBias = 2.0f;
	m_fNormalBias = 1.0f;
	bTexLight = false;
	m_bNegLight = false;
	m_pGodRaysTargetSettings = NULL;
	m_flGodRaysTransitionStart = 0;
	m_flGodRaysTransitionFraction = 0;
	memset( &m_GodRaysStartSettings, 0, sizeof( m_GodRaysStartSettings ) );
	m_pTargetSettings = NULL;
	m_flTransitionStart = 0;
	m_flTransitionFraction = 0;
	memset( &m_StartSettings, 0, sizeof( m_StartSettings ) );
	m_bThinking = false;
	lightName = MAKE_STRING( "Unnamed CNewLightPoint" );
	m_bLightnGodRayMode = 0;
	m_bEnableGodRays = false;
	m_fDensity = 1.0f;
	m_fWeight = 1.0f;
	m_fDecay = 1.0f;
	m_fExposure = 2.5f;
	m_fDistFactor = 1.0f;
	{ color32 c = { 255, 255, 255, 255 }; m_tColorInner = c; }
	m_fDiskRadius = 0.02f;
	{ color32 c = { 255, 255, 255, 255 }; m_tColorRays = c; }
	m_nGodRaysType = 0;
	m_fDiskInnerSizePercent = 1.0f;
	{ color32 c = { 255, 255, 255, 255 }; m_tColorOuter = c; }
	m_fEll_FR_ConstA = 1.0f;
	m_fEll_FR_ConstB = 0;
	m_fEll_SR_ConstA = 1.0f;
	m_fEll_SR_ConstB = 0;
	m_fEll_RRF_ConstA = 1.0f;
	m_fEll_RRF_ConstB = 0;
	m_fRotSpeed = 0;
	m_fRotPatternFreq = 10.0f;
	m_bEnableWorldSpace = false;
	m_fAlphaDiskInner = 1.0f;
	m_fAlphaDiskOuter = 1.0f;
	m_bUseToneMapRays = true;
	m_bUseToneMapDisk = true;
	m_bSRO_Brush = true;
	m_bSRO_StaticProp = true;
	m_bSRO_DynProps = true;
	m_bSRO_Trans = true;
}

CNewLightPoint::~CNewLightPoint()
{
	if ( selectedNewLight == this )
		selectedNewLight = NULL;
}

bool CNewLightPoint::KeyValue( const char *szKeyName, const char *szValue )
{
	return BaseClass::KeyValue( szKeyName, szValue );
}

void CNewLightPoint::OnRestore()
{
	BaseClass::OnRestore();
}

void CNewLightPoint::Spawn()
{
	BaseClass::Spawn();
	AddEFlags( EFL_FORCE_CHECK_TRANSMIT );
	SetSolid( SOLID_NONE );
	SetCollisionGroup( BMSCOLLISION_GROUP_EDITOR );

	if ( nr_light_spot_bbox_optimizie.GetInt() == 3 )
	{
		SetCollisionBounds( Vector( -16.0f, -16.0f, -16.0f ), Vector( 16.0f, 16.0f, 16.0f ) );
	}
	else
	{
		float flSize = MIN( m_fRange, 8191.0f );
		SetCollisionBounds( Vector( -flSize, -flSize, -flSize ), Vector( flSize, flSize, flSize ) );
	}

	SetThink( &CNewLightPoint::ThinkLight );
	m_bThinking = false;
	lightName = GetEntityName();
}

void CNewLightPoint::TurnOn()
{
	m_bEnabled = true;
}

void CNewLightPoint::TurnOff()
{
	m_bEnabled = false;
}

void CNewLightPoint::Toggle()
{
	if ( !m_bEnabled )
		TurnOn();
	else
		TurnOff();
}

void CNewLightPoint::TurnOnGodRays()
{
	m_bEnableGodRays = true;
}

void CNewLightPoint::TurnOffGodRays()
{
	m_bEnableGodRays = false;
}

void CNewLightPoint::ChangeSettingsGodRays( CGodRaysSettings *pSettings )
{
	if ( !m_pGodRaysTargetSettings && !m_bThinking )
	{
		SetNextThink( gpGlobals->curtime );
		m_bThinking = true;
	}

	m_GodRaysStartSettings.SetUpFromLight( this );
	m_pGodRaysTargetSettings = pSettings;
	m_flGodRaysTransitionStart = gpGlobals->curtime;
	m_flGodRaysTransitionFraction = 0;
}

void CNewLightPoint::ChangeSettingsLight( CNewLightsSettings *pSettings )
{
	if ( !m_pTargetSettings && !m_bThinking )
	{
		SetNextThink( gpGlobals->curtime );
		m_bThinking = true;
	}

	m_StartSettings.SetUpFromLight( this );
	m_pTargetSettings = pSettings;
	m_flTransitionStart = gpGlobals->curtime;
	m_flTransitionFraction = 0;
}

void CNewLightPoint::SetLightColor( unsigned char r, unsigned char g, unsigned char b, unsigned char a )
{
#ifdef BMS_WIN32_SERVER
	m_tColor.SetR( r );
	m_tColor.SetG( g );
	m_tColor.SetB( b );
	m_tColor.SetA( a );
#else
	m_tColor.Init( r, g, b, a );
#endif
}

void CNewLightPoint::InputToggle( inputdata_t &inputdata )
{
	Toggle();
}

void CNewLightPoint::InputTurnOn( inputdata_t &inputdata )
{
	TurnOn();
}

void CNewLightPoint::InputTurnOff( inputdata_t &inputdata )
{
	TurnOff();
}

void CNewLightPoint::InputTurnOnGodRays( inputdata_t &inputdata )
{
	TurnOnGodRays();
}

void CNewLightPoint::InputTurnOffGodRays( inputdata_t &inputdata )
{
	TurnOffGodRays();
}

void CNewLightPoint::InputSetIntensityForLight( inputdata_t &inputdata )
{
	m_fIntensity = inputdata.value.Float();
}

void CNewLightPoint::InputSetColor( inputdata_t &inputdata )
{
#ifdef BMS_WIN32_SERVER
	m_tColor.Set( inputdata.value.Color32() );
#else
	m_tColor = inputdata.value.Color32();
#endif
}

void CNewLightPoint::OnNewLightSelectedFromPicker()
{
#ifdef _MSC_VER
	m_bLEditorSelected = true;
#else
	if ( !m_bLEditorSelected )
		m_bLEditorSelected.GetForModify() = true;
#endif
	selectedNewLight = this;

	le_light_Pos.SetValue( GetAbsOrigin() );
	le_light_Range.SetValue( m_fRange );
	Vector vecColor;
	vecColor.x = m_tColorAmbient.GetR();
	vecColor.y = m_tColorAmbient.GetG();
	vecColor.z = m_tColorAmbient.GetB();
	le_light_ColAmbient.SetValue( vecColor );
	vecColor.x = m_tColor.GetR();
	vecColor.y = m_tColor.GetG();
	vecColor.z = m_tColor.GetB();
	le_light_Col.SetValue( vecColor );
	le_light_Intensity.SetValue( m_fIntensity );
	le_light_SpecMul.SetValue( m_fSpecMultiplier );
	le_light_lightstyle.SetValue( m_iStyle );
	le_light_shadow_bias_depth.SetValue( m_fDepthBias );
	le_light_shadow_bias_slope.SetValue( m_fSlopeDepthBias );
	le_light_shadow_nearZ.SetValue( m_fNearZ );

	le_gr_density.SetValue( m_fDensity );
	le_gr_weight.SetValue( m_fWeight );
	le_gr_exposure.SetValue( m_fExposure );
	le_gr_distfactor.SetValue( m_fDistFactor );
	le_gr_radius.SetValue( m_fDiskRadius );

	char szColor[32];
	V_snprintf( szColor, sizeof( szColor ), "%d %d %d %d", m_tColorInner.GetR(), m_tColorInner.GetG(), m_tColorInner.GetB(), m_tColorInner.GetA() );
	le_gr_col_inner.SetValue( szColor );
	V_snprintf( szColor, sizeof( szColor ), "%d %d %d %d", m_tColorOuter.GetR(), m_tColorOuter.GetG(), m_tColorOuter.GetB(), m_tColorOuter.GetA() );
	le_gr_col_outer.SetValue( szColor );
	V_snprintf( szColor, sizeof( szColor ), "%d %d %d %d", m_tColorRays.GetR(), m_tColorRays.GetG(), m_tColorRays.GetB(), m_tColorRays.GetA() );
	le_gr_col_rays.SetValue( szColor );

	le_gr_godray_type.SetValue( m_nGodRaysType );
	le_gr_radius_inner_perc.SetValue( m_fDiskInnerSizePercent );
	le_gr_ell_FR_constA.SetValue( m_fEll_FR_ConstA );
	le_gr_ell_FR_constB.SetValue( m_fEll_FR_ConstB );
	le_gr_ell_SR_constA.SetValue( m_fEll_SR_ConstA );
	le_gr_ell_SR_constB.SetValue( m_fEll_SR_ConstB );
	le_gr_ell_RRF_constA.SetValue( m_fEll_RRF_ConstA );
	le_gr_ell_RRF_constB.SetValue( m_fEll_RRF_ConstB );
	le_gr_ell_rotspeed.SetValue( m_fRotSpeed );
	le_gr_ell_rot_pattern.SetValue( m_fRotPatternFreq );
	le_gr_worldspace_enable.SetValue( m_bEnableWorldSpace );
	le_gr_alpha_disk_inner.SetValue( m_fAlphaDiskInner );
	le_gr_alpha_disk_outer.SetValue( m_fAlphaDiskOuter );
	le_gr_tonemap_rays.SetValue( m_bUseToneMapRays );
	le_gr_tonemap_disk.SetValue( m_bUseToneMapDisk );

	if ( !m_bThinking )
	{
		SetNextThink( gpGlobals->curtime + 0.16f );
		m_bThinking = true;
	}
}

void CNewLightPoint::ThinkLight()
{
	m_bThinking = false;

	if ( m_pTargetSettings )
	{
		float flElapsed = gpGlobals->curtime - m_flTransitionStart;
		m_flTransitionFraction = powf( flElapsed / m_pTargetSettings->m_fTimeToChangeInSec, nr_light_settings_transition_exp.GetFloat() );
		m_StartSettings.Change( this, &m_pTargetSettings->mySettings, m_flTransitionFraction );
		if ( m_flTransitionFraction > 1.0f )
		{
			m_pTargetSettings = NULL;
			m_flTransitionStart = 0;
		}
		else
		{
			SetNextThink( gpGlobals->curtime + 0.016f );
			m_bThinking = true;
		}
	}

	if ( m_pGodRaysTargetSettings )
	{
		m_flGodRaysTransitionFraction = ( gpGlobals->curtime - m_flGodRaysTransitionStart ) / m_pGodRaysTargetSettings->m_fTimeToChangeInSec;
		m_GodRaysStartSettings.ChangePoint( this, &m_pGodRaysTargetSettings->mySettings, m_flGodRaysTransitionFraction );
		if ( m_flGodRaysTransitionFraction > 1.0f )
		{
			m_pGodRaysTargetSettings = NULL;
			m_flGodRaysTransitionStart = 0;
		}
		else
		{
			if ( !m_bThinking )
			{
				SetNextThink( gpGlobals->curtime + 0.016f );
				m_bThinking = true;
			}
		}
	}

	if ( selectedNewLight != this )
	{
		m_bLEditorSelected = false;
	}

	if ( m_bLEditorSelected )
	{
		float vals[4];
		UTIL_StringToFloatArray( vals, 3, le_light_Pos.GetString() );
		Vector vecPos( vals[0], vals[1], vals[2] );
		SetAbsOrigin( vecPos );
		m_fRange = le_light_Range.GetFloat();

		color32 col;
		UTIL_StringToColor32( &col, le_light_ColAmbient.GetString() );
		m_tColorAmbient.SetR( col.r );
		m_tColorAmbient.SetG( col.g );
		m_tColorAmbient.SetB( col.b );
		UTIL_StringToColor32( &col, le_light_Col.GetString() );
		m_tColor.SetR( col.r );
		m_tColor.SetG( col.g );
		m_tColor.SetB( col.b );

		m_fIntensity = le_light_Intensity.GetFloat();
		m_fSpecMultiplier = le_light_SpecMul.GetFloat();
		m_iStyle = le_light_lightstyle.GetInt();
		m_fDepthBias = le_light_shadow_bias_depth.GetFloat();
		m_fSlopeDepthBias = le_light_shadow_bias_slope.GetFloat();
		m_fNearZ = le_light_shadow_nearZ.GetFloat();

		m_fDensity = le_gr_density.GetFloat();
		m_fWeight = le_gr_weight.GetFloat();
		m_fExposure = le_gr_exposure.GetFloat();
		m_fDistFactor = le_gr_distfactor.GetFloat();
		m_fDiskRadius = le_gr_radius.GetFloat();

		UTIL_StringToColor32( &col, le_gr_col_inner.GetString() );
		m_tColorInner.SetR( col.r );
		m_tColorInner.SetG( col.g );
		m_tColorInner.SetB( col.b );
		m_tColorInner.SetA( col.a );
		UTIL_StringToColor32( &col, le_gr_col_outer.GetString() );
		m_tColorOuter.SetR( col.r );
		m_tColorOuter.SetG( col.g );
		m_tColorOuter.SetB( col.b );
		m_tColorOuter.SetA( col.a );
		UTIL_StringToColor32( &col, le_gr_col_rays.GetString() );
		m_tColorRays.SetR( col.r );
		m_tColorRays.SetG( col.g );
		m_tColorRays.SetB( col.b );
		m_tColorRays.SetA( col.a );

		m_nGodRaysType = le_gr_godray_type.GetInt();
		m_fDiskInnerSizePercent = le_gr_radius_inner_perc.GetFloat();
		m_fEll_FR_ConstA = le_gr_ell_FR_constA.GetFloat();
		m_fEll_FR_ConstB = le_gr_ell_FR_constB.GetFloat();
		m_fEll_SR_ConstA = le_gr_ell_SR_constA.GetFloat();
		m_fEll_SR_ConstB = le_gr_ell_SR_constB.GetFloat();
		m_fEll_RRF_ConstA = le_gr_ell_RRF_constA.GetFloat();
		m_fEll_RRF_ConstB = le_gr_ell_RRF_constB.GetFloat();
		m_fRotSpeed = le_gr_ell_rotspeed.GetFloat();
		m_fRotPatternFreq = le_gr_ell_rot_pattern.GetFloat();
		m_bEnableWorldSpace = le_gr_worldspace_enable.GetBool();
		m_fAlphaDiskInner = le_gr_alpha_disk_inner.GetFloat();
		m_fAlphaDiskOuter = le_gr_alpha_disk_outer.GetFloat();
		m_bUseToneMapRays = le_gr_tonemap_rays.GetBool();
		m_bUseToneMapDisk = le_gr_tonemap_disk.GetBool();

		if ( !m_bThinking )
		{
			SetNextThink( gpGlobals->curtime + 0.016f );
			m_bThinking = true;
		}
	}
}

//-----------------------------------------------------------------------------
// CNewLightSpot
//-----------------------------------------------------------------------------
LINK_ENTITY_TO_CLASS( newlight_spot, CNewLightSpot );	// sizeof 1060

IMPLEMENT_SERVERCLASS_ST( CNewLightSpot, DT_NewLightSpot )
	SendPropBool( SENDINFO( m_bLEditorSelected ) ),	// +0x3ac
	SendPropBool( SENDINFO( m_bReverseDir ) ),	// +0x3ad
	SendPropBool( SENDINFO( m_bEnabled ) ),	// +0x3ae
	SendPropInt( SENDINFO( m_iStyle ) ),	// +0x3b0
	SendPropInt( SENDINFO( m_tColorAmbient ), 32, SPROP_UNSIGNED, SendProxy_Color32ToInt32 ),	// +0x3b4
	SendPropInt( SENDINFO( m_tColor ), 32, SPROP_UNSIGNED, SendProxy_Color32ToInt32 ),	// +0x3b8
	SendPropFloat( SENDINFO( m_fIntensity ), 0, SPROP_NOSCALE ),	// +0x3bc
	SendPropFloat( SENDINFO( m_fSpecMultiplier ), 0, SPROP_NOSCALE ),	// +0x3c0
	SendPropFloat( SENDINFO( m_fRange ), 0, SPROP_NOSCALE ),	// +0x3c4
	SendPropFloat( SENDINFO( phi ), 0, SPROP_NOSCALE ),	// +0x3c8
	SendPropFloat( SENDINFO( theta ), 0, SPROP_NOSCALE ),	// +0x3cc
	SendPropFloat( SENDINFO( angularFallOff ), 0, SPROP_NOSCALE ),	// +0x3d0
	SendPropInt( SENDINFO( m_tLightType ) ),	// +0x3d4
	SendPropBool( SENDINFO( m_bHasShadow ) ),	// +0x3d8
	SendPropInt( SENDINFO( m_tShadowLod ) ),	// +0x3dc
	SendPropFloat( SENDINFO( m_fShadowRadius ), 0, SPROP_NOSCALE ),	// +0x3e0
	SendPropFloat( SENDINFO( m_fNearZ ), 0, SPROP_NOSCALE ),	// +0x3e4
	SendPropFloat( SENDINFO( m_fDepthBias ), 0, SPROP_NOSCALE ),	// +0x3e8
	SendPropFloat( SENDINFO( m_fSlopeDepthBias ), 0, SPROP_NOSCALE ),	// +0x3ec
	SendPropFloat( SENDINFO( m_fNormalBias ), 0, SPROP_NOSCALE ),	// +0x3f0
	SendPropFloat( SENDINFO( m_fShadowFOV ), 0, SPROP_NOSCALE ),	// +0x3f4
	SendPropBool( SENDINFO( bTexLight ) ),	// +0x3f8
	SendPropStringT( SENDINFO( texName ) ),	// +0x3fc
	SendPropInt( SENDINFO( m_nTexCookieFramesX ) ),	// +0x400
	SendPropInt( SENDINFO( m_nTexCookieFramesY ) ),	// +0x404
	SendPropFloat( SENDINFO( m_fTexCookieFps ), 0, SPROP_NOSCALE ),	// +0x408
	SendPropBool( SENDINFO( bTexCookieScrollMode ) ),	// +0x40c
	SendPropFloat( SENDINFO( m_fTexCookieScrollSpeedU ), 0, SPROP_NOSCALE ),	// +0x410
	SendPropFloat( SENDINFO( m_fTexCookieScrollSpeedV ), 0, SPROP_NOSCALE ),	// +0x414
	SendPropBool( SENDINFO( m_bNegLight ) ),	// +0x418
	SendPropStringT( SENDINFO( lightName ) ),	// +0x41c
	SendPropBool( SENDINFO( m_bSRO_Brush ) ),	// +0x420
	SendPropBool( SENDINFO( m_bSRO_StaticProp ) ),	// +0x421
	SendPropBool( SENDINFO( m_bSRO_DynProps ) ),	// +0x422
	SendPropBool( SENDINFO( m_bSRO_Trans ) ),	// +0x423
END_SEND_TABLE()

BEGIN_DATADESC( CNewLightSpot )	// base CBaseEntity
	DEFINE_KEYFIELD( m_bReverseDir, FIELD_BOOLEAN, "ReverseDir" ),	// +0x3ad
	DEFINE_KEYFIELD( m_bEnabled, FIELD_BOOLEAN, "Enabled" ),	// +0x3ae
	DEFINE_KEYFIELD( m_iStyle, FIELD_INTEGER, "style" ),	// +0x3b0
	DEFINE_KEYFIELD( m_tColorAmbient, FIELD_COLOR32, "LightColorAmbient" ),	// +0x3b4
	DEFINE_KEYFIELD( m_tColor, FIELD_COLOR32, "LightColor" ),	// +0x3b8
	DEFINE_KEYFIELD( m_fIntensity, FIELD_FLOAT, "Intensity" ),	// +0x3bc
	DEFINE_KEYFIELD( m_fSpecMultiplier, FIELD_FLOAT, "SpecMultiplier" ),	// +0x3c0
	DEFINE_KEYFIELD( m_fRange, FIELD_FLOAT, "Range" ),	// +0x3c4
	DEFINE_KEYFIELD( phi, FIELD_FLOAT, "phi" ),	// +0x3c8
	DEFINE_KEYFIELD( theta, FIELD_FLOAT, "theta" ),	// +0x3cc
	DEFINE_KEYFIELD( angularFallOff, FIELD_FLOAT, "angularFallOff" ),	// +0x3d0
	DEFINE_KEYFIELD( m_tLightType, FIELD_INTEGER, "LightType" ),	// +0x3d4
	DEFINE_KEYFIELD( m_bHasShadow, FIELD_BOOLEAN, "HasShadow" ),	// +0x3d8
	DEFINE_KEYFIELD( m_tShadowLod, FIELD_INTEGER, "ShadowLod" ),	// +0x3dc
	DEFINE_KEYFIELD( m_fShadowRadius, FIELD_FLOAT, "ShadowRadius" ),	// +0x3e0
	DEFINE_KEYFIELD( m_fNearZ, FIELD_FLOAT, "NearZ" ),	// +0x3e4
	DEFINE_KEYFIELD( m_fDepthBias, FIELD_FLOAT, "DepthBias" ),	// +0x3e8
	DEFINE_KEYFIELD( m_fSlopeDepthBias, FIELD_FLOAT, "SlopeDepthBias" ),	// +0x3ec
	DEFINE_KEYFIELD( m_fNormalBias, FIELD_FLOAT, "NormalBias" ),	// +0x3f0
	DEFINE_KEYFIELD( m_fShadowFOV, FIELD_FLOAT, "ShadowFOV" ),	// +0x3f4
	DEFINE_KEYFIELD( bTexLight, FIELD_BOOLEAN, "bTexLight" ),	// +0x3f8
	DEFINE_KEYFIELD( texName, FIELD_STRING, "texName" ),	// +0x3fc
	DEFINE_KEYFIELD( m_nTexCookieFramesX, FIELD_INTEGER, "TexCookieFramesX" ),	// +0x400
	DEFINE_KEYFIELD( m_nTexCookieFramesY, FIELD_INTEGER, "TexCookieFramesY" ),	// +0x404
	DEFINE_KEYFIELD( m_fTexCookieFps, FIELD_FLOAT, "TexCookieFps" ),	// +0x408
	DEFINE_KEYFIELD( bTexCookieScrollMode, FIELD_BOOLEAN, "bTexCookieScrollMode" ),	// +0x40c
	DEFINE_KEYFIELD( m_fTexCookieScrollSpeedU, FIELD_FLOAT, "fScrollSpeedU" ),	// +0x410
	DEFINE_KEYFIELD( m_fTexCookieScrollSpeedV, FIELD_FLOAT, "fScrollSpeedV" ),	// +0x414
	DEFINE_KEYFIELD( m_bNegLight, FIELD_BOOLEAN, "bNegLight" ),	// +0x418
	DEFINE_FIELD( lightName, FIELD_STRING ),	// +0x41c
	DEFINE_KEYFIELD( m_bSRO_Brush, FIELD_BOOLEAN, "m_bSRO_Brush" ),	// +0x420
	DEFINE_KEYFIELD( m_bSRO_StaticProp, FIELD_BOOLEAN, "m_bSRO_StaticProp" ),	// +0x421
	DEFINE_KEYFIELD( m_bSRO_DynProps, FIELD_BOOLEAN, "m_bSRO_DynProps" ),	// +0x422
	DEFINE_KEYFIELD( m_bSRO_Trans, FIELD_BOOLEAN, "m_bSRO_Trans" ),	// +0x423
	DEFINE_INPUTFUNC( FIELD_VOID, "Toggle", InputToggle ),
	DEFINE_INPUTFUNC( FIELD_VOID, "TurnOn", InputTurnOn ),
	DEFINE_INPUTFUNC( FIELD_VOID, "TurnOff", InputTurnOff ),
	DEFINE_INPUTFUNC( FIELD_FLOAT, "SetIntensityForLight", InputSetIntensityForLight ),
	DEFINE_INPUTFUNC( FIELD_COLOR32, "SetColorLight", InputSetColor ),
	DEFINE_INPUTFUNC( FIELD_VOID, "InputFixRotBugDueToTram", InputFixRotationBugDueToTram ),
	DEFINE_FUNCTION( ThinkLight ),
END_DATADESC()

CNewLightSpot::CNewLightSpot()
	: m_bThinking( false )
	, m_bLEditorSelected( false )
	, m_bReverseDir( false )
	, m_bEnabled( true )
	, m_fIntensity( 5000.0f )
	, m_fSpecMultiplier( 1.0f )
	, m_fRange( 100.0f )
	, phi( 0.0f )
	, theta( 0.0f )
	, angularFallOff( 0.0f )
	, m_tLightType( 0 )
	, m_bHasShadow( false )
	, m_tShadowLod( 0 )
	, m_fShadowRadius( -1.0f )
	, m_fShadowFOV( 0.0f )
	, m_nTexCookieFramesX( 1 )
	, m_nTexCookieFramesY( 1 )
	, m_fTexCookieFps( 0.0f )
	, bTexCookieScrollMode( false )
	, m_fTexCookieScrollSpeedU( 0.0f )
	, m_fTexCookieScrollSpeedV( 0.0f )
{
	color32 col = { 255, 255, 255, 1 };
	m_tColor = col;
	m_fNearZ = 10.0f;
	m_fDepthBias = 0.0002f;
	m_fSlopeDepthBias = 2.0f;
	m_fNormalBias = 1.0f;
	bTexLight = false;
	m_bNegLight = false;
	m_pTargetSettings = NULL;
	m_flTransitionStart = 0;
	m_flTransitionFraction = 0;
	memset( &m_StartSettings, 0, sizeof( m_StartSettings ) );
	lightName = MAKE_STRING( "Unnamed CNewLightSpot" );
	m_bSRO_Brush = true;
	m_bSRO_StaticProp = true;
	m_bSRO_DynProps = true;
	m_bSRO_Trans = true;
}

CNewLightSpot::~CNewLightSpot()
{
	if ( selectedNewLight == this )
		selectedNewLight = NULL;
}

bool CNewLightSpot::KeyValue( const char *szKeyName, const char *szValue )
{
	return BaseClass::KeyValue( szKeyName, szValue );
}

void CNewLightSpot::TurnOn()
{
	m_bEnabled = true;
}

void CNewLightSpot::TurnOff()
{
	m_bEnabled = false;
}

void CNewLightSpot::Toggle()
{
	if ( !m_bEnabled )
		TurnOn();
	else
		TurnOff();
}

void CNewLightSpot::SetUpBBoxCone()
{
	Vector vecOrigin = GetAbsOrigin();
	QAngle angAbs = GetAbsAngles();

	if ( nr_light_spot_bbox_optimizie.GetInt() == 3 )
	{
		Vector vecMin( -16, -16, -16 );
		Vector vecMax( 16, 16, 16 );
		SetCollisionBounds( vecMin, vecMax );
		return;
	}
	if ( nr_light_spot_bbox_optimizie.GetInt() == 0 )
	{
		float flSize = MIN( m_fRange, 8191.0f );
		Vector vecMin( -flSize, -flSize, -flSize );
		Vector vecMax( flSize, flSize, flSize );
		SetCollisionBounds( vecMin, vecMax );
		return;
	}
	if ( nr_light_spot_bbox_optimizie.GetInt() == 1 )
	{
		float flSize = MIN( m_fRange, 8191.0f );
		Vector vecMin( 0, -flSize, -flSize );
		Vector vecMax( flSize, flSize, flSize );
		SetCollisionBounds( vecMin, vecMax );
		return;
	}

	float flRange = m_fRange;
	float flRadius = flRange;
	if ( !nr_light_spot_mesh_volumesize_large.GetBool() )
	{
		float flHalfAngle = DEG2RAD( phi * 0.5f );
#ifdef BMS_WIN32_SERVER
		if ( !( flHalfAngle > DEG2RAD( 88.0f ) && flHalfAngle < DEG2RAD( 92.0f ) ) )
#else
		if ( flHalfAngle <= DEG2RAD( 88.0f ) || flHalfAngle >= DEG2RAD( 92.0f ) )
#endif
		{
			float flAng = flHalfAngle + DEG2RAD( 1.0f );
			flRadius = fabsf( sinf( flAng ) ) * ( flRange / ( fabsf( cosf( flAng ) ) + FLT_MIN ) ) + 1.0f;
		}
	}

	Vector vecPos = vec3_origin;
	Vector vecMins = vecPos;
	Vector vecMaxs = vecPos;

	Vector vecForward;
#ifdef BMS_WIN32_SERVER
	QAngle angles = GetAbsAngles();
	if ( !m_bReverseDir )
		angles.x *= -1.0f;
	angles.z = 0.0f;
	AngleVectors( QAngle( angles ), &vecForward );
	VectorNormalize( vecForward );
	Vector vecDir = vecForward.Normalized();
	Vector vecRight = CrossProduct( Vector( 0, 0, 1 ), vecDir );
#else
	const QAngle &absAng = GetAbsAngles();
	float flPitch = absAng.x;
	float flYaw = absAng.y;
	if ( !m_bReverseDir )
		flPitch = -flPitch;
	QAngle angles( flPitch, flYaw, 0.0f );
	AngleVectors( angles, &vecForward );
	vecForward.NormalizeInPlace();
	Vector vecDir = vecForward;
	vecDir.NormalizeInPlace();
	Vector vecRight( -vecDir.y, vecDir.x, 0.0f );
#endif
	vecRight.NormalizeInPlace();
	vecRight.NormalizeInPlace();
	Vector vecUp = CrossProduct( vecDir, vecRight );

	Vector vecEnd = vecPos + vecDir * flRange;
	AddPointToBounds( vecPos + vecEnd, vecMins, vecMaxs );
#ifdef BMS_WIN32_SERVER
	vecRight = vecRight * flRadius;
	vecUp = vecUp * flRadius;
	AddPointToBounds( vecPos + vecRight + vecUp, vecMins, vecMaxs );
	AddPointToBounds( vecPos + vecRight - vecUp, vecMins, vecMaxs );
	AddPointToBounds( vecPos - vecRight + vecUp, vecMins, vecMaxs );
	AddPointToBounds( vecPos - vecRight - vecUp, vecMins, vecMaxs );
	AddPointToBounds( vecEnd + vecRight + vecUp, vecMins, vecMaxs );
	AddPointToBounds( vecEnd + vecRight - vecUp, vecMins, vecMaxs );
	AddPointToBounds( vecEnd - vecRight + vecUp, vecMins, vecMaxs );
	AddPointToBounds( vecEnd - vecRight - vecUp, vecMins, vecMaxs );
#else
	AddPointToBounds( vecPos + vecRight * flRadius + vecUp * flRadius, vecMins, vecMaxs );
	AddPointToBounds( vecPos + vecRight * flRadius - vecUp * flRadius, vecMins, vecMaxs );
	AddPointToBounds( vecPos - vecRight * flRadius + vecUp * flRadius, vecMins, vecMaxs );
	AddPointToBounds( vecPos - vecRight * flRadius - vecUp * flRadius, vecMins, vecMaxs );
	AddPointToBounds( vecEnd + vecRight * flRadius + vecUp * flRadius, vecMins, vecMaxs );
	AddPointToBounds( vecEnd + vecRight * flRadius - vecUp * flRadius, vecMins, vecMaxs );
	AddPointToBounds( vecEnd - vecRight * flRadius + vecUp * flRadius, vecMins, vecMaxs );
	AddPointToBounds( vecEnd - vecRight * flRadius - vecUp * flRadius, vecMins, vecMaxs );
#endif
	SetCollisionBounds( vecMins, vecMaxs );
}

void CNewLightSpot::InputFixRotationBugDueToTram( inputdata_t &inputdata )
{
	SetUpBBoxCone();
}

void CNewLightSpot::OnRestore()
{
	BaseClass::OnRestore();
	SetUpBBoxCone();
}

void CNewLightSpot::Spawn()
{
	BaseClass::Spawn();

	m_nTexCookieFramesX = Max( 1, m_nTexCookieFramesX.Get() );
	m_nTexCookieFramesY = Max( 1, m_nTexCookieFramesY.Get() );

	AddEFlags( EFL_FORCE_CHECK_TRANSMIT );
	SetSolid( SOLID_NONE );
	SetCollisionGroup( BMSCOLLISION_GROUP_EDITOR );
	SetUpBBoxCone();

	SetThink( &CNewLightSpot::ThinkLight );
	m_bThinking = false;
	lightName = GetEntityName();
}

void CNewLightSpot::ChangeSettingsLight( CNewLightsSettings *pSettings )
{
	if ( !m_pTargetSettings && !m_bThinking )
	{
		SetNextThink( gpGlobals->curtime );
		m_bThinking = true;
	}

	m_StartSettings.SetUpFromLight( this );
	m_pTargetSettings = pSettings;
	m_flTransitionStart = gpGlobals->curtime;
	m_flTransitionFraction = 0;
}

void CNewLightSpot::InputToggle( inputdata_t &inputdata )
{
	Toggle();
}

void CNewLightSpot::InputTurnOn( inputdata_t &inputdata )
{
	TurnOn();
}

void CNewLightSpot::InputTurnOff( inputdata_t &inputdata )
{
	TurnOff();
}

void CNewLightSpot::InputSetIntensityForLight( inputdata_t &inputdata )
{
	m_fIntensity = inputdata.value.Float();
}

void CNewLightSpot::InputSetColor( inputdata_t &inputdata )
{
#ifdef BMS_WIN32_SERVER
	m_tColor.Set( inputdata.value.Color32() );
#else
	m_tColor = inputdata.value.Color32();
#endif
}

void CNewLightSpot::OnNewLightSelectedFromPicker()
{
#ifdef _MSC_VER
	m_bLEditorSelected = true;
#else
	if ( !m_bLEditorSelected )
		m_bLEditorSelected.GetForModify() = true;
#endif
	selectedNewLight = this;

	le_light_Pos.SetValue( GetAbsOrigin() );
	le_light_Range.SetValue( m_fRange );
	Vector vecColor;
	vecColor.x = m_tColorAmbient.GetR();
	vecColor.y = m_tColorAmbient.GetG();
	vecColor.z = m_tColorAmbient.GetB();
	le_light_ColAmbient.SetValue( vecColor );
	vecColor.x = m_tColor.GetR();
	vecColor.y = m_tColor.GetG();
	vecColor.z = m_tColor.GetB();
	le_light_Col.SetValue( vecColor );
	le_light_Intensity.SetValue( m_fIntensity );
	le_light_SpecMul.SetValue( m_fSpecMultiplier );
	le_light_lightstyle.SetValue( m_iStyle );

	vecColor.x = GetAbsAngles().x;
	vecColor.y = GetAbsAngles().y;
	vecColor.z = GetAbsAngles().z;
	le_light_angles.SetValue( vecColor );
	Vector vecDir;
	QAngle angles( vecColor.x, vecColor.y, vecColor.z );
	AngleVectors( angles, &vecDir );
#ifdef _MSC_VER
	VectorNormalize( vecDir );
	vecDir.x *= -1.0f;
	vecDir.y *= -1.0f;
	vecDir.z *= -1.0f;
#else
	vecDir.NormalizeInPlace();
	vecDir = -vecDir;
#endif
	le_light_dir.SetValue( vecDir );

	le_light_innerangle.SetValue( theta );
	le_light_outerangle.SetValue( phi );
	le_light_anglefalloff.SetValue( angularFallOff );
	le_light_shadow_bias_depth.SetValue( m_fDepthBias );
	le_light_shadow_bias_slope.SetValue( m_fSlopeDepthBias );
	le_light_shadow_nearZ.SetValue( m_fNearZ );

	if ( !m_bThinking )
	{
		SetNextThink( gpGlobals->curtime + 0.16f );
		m_bThinking = true;
	}
}

void CNewLightSpot::ThinkLight()
{
	m_bThinking = false;

	if ( m_pTargetSettings )
	{
		float flElapsed = gpGlobals->curtime - m_flTransitionStart;
		m_flTransitionFraction = powf( flElapsed / m_pTargetSettings->m_fTimeToChangeInSec, nr_light_settings_transition_exp.GetFloat() );
		m_StartSettings.Change( this, &m_pTargetSettings->mySettings, m_flTransitionFraction );
		if ( m_flTransitionFraction > 1.0f )
		{
			m_pTargetSettings = NULL;
			m_flTransitionStart = 0;
		}
		else
		{
			SetNextThink( gpGlobals->curtime + 0.016f );
			m_bThinking = true;
		}
	}

	if ( selectedNewLight != this )
	{
		m_bLEditorSelected = false;
	}

	if ( m_bLEditorSelected )
	{
		float vals[4];
		UTIL_StringToFloatArray( vals, 3, le_light_Pos.GetString() );
		Vector vecPos( vals[0], vals[1], vals[2] );
		SetAbsOrigin( vecPos );
		m_fRange = le_light_Range.GetFloat();

		color32 col;
		UTIL_StringToColor32( &col, le_light_ColAmbient.GetString() );
		m_tColorAmbient.SetR( col.r );
		m_tColorAmbient.SetG( col.g );
		m_tColorAmbient.SetB( col.b );
		UTIL_StringToColor32( &col, le_light_Col.GetString() );
		m_tColor.SetR( col.r );
		m_tColor.SetG( col.g );
		m_tColor.SetB( col.b );

		m_fIntensity = le_light_Intensity.GetFloat();
		m_fSpecMultiplier = le_light_SpecMul.GetFloat();
		m_iStyle = le_light_lightstyle.GetInt();

		QAngle angles;
		if ( le_light_dir_override.GetBool() )
		{
			UTIL_StringToFloatArray( vals, 3, le_light_dir.GetString() );
			Vector vecDir;
			vecDir.x = vals[0];
			vecDir.y = vals[1];
			vecDir.z = vals[2];
			vecDir.NormalizeInPlace();
			vecDir *= -1.0f;
			VectorAngles( vecDir, angles );
			le_light_angles.SetValue( Vector( angles.x, angles.y, angles.z ) );
		}
		else
		{
			UTIL_StringToFloatArray( vals, 3, le_light_angles.GetString() );
			angles = QAngle( vals[0], vals[1], vals[2] );
			Vector vecDir;
			AngleVectors( angles, &vecDir );
#ifdef _MSC_VER
			VectorNormalize( vecDir );
			vecDir.x *= -1.0f;
			vecDir.y *= -1.0f;
			vecDir.z *= -1.0f;
#else
			vecDir.NormalizeInPlace();
			vecDir = -vecDir;
#endif
			le_light_dir.SetValue( vecDir );
		}
		SetAbsAngles( angles );

		theta = le_light_innerangle.GetFloat();
		phi = le_light_outerangle.GetFloat();
		angularFallOff = le_light_anglefalloff.GetInt();
		m_fDepthBias = le_light_shadow_bias_depth.GetFloat();
		m_fSlopeDepthBias = le_light_shadow_bias_slope.GetFloat();
		m_fNearZ = le_light_shadow_nearZ.GetFloat();

		if ( !m_bThinking )
		{
			SetNextThink( gpGlobals->curtime + 0.016f );
			m_bThinking = true;
		}
	}
}

//-----------------------------------------------------------------------------
// CGodRaysSettings
//-----------------------------------------------------------------------------
LINK_ENTITY_TO_CLASS( godrays_settings, CGodRaysSettings );	// sizeof 928

BEGIN_DATADESC( CGodRaysSettings )	// base CBaseEntity
	DEFINE_KEYFIELD( m_szNameTarget, FIELD_STRING, "TargetGodRays" ),	// +0x36c
	DEFINE_KEYFIELD( m_fTimeToChangeInSec, FIELD_FLOAT, "TransitionTime" ),	// +0x370
	DEFINE_KEYFIELD( m_nLightType, FIELD_INTEGER, "LightType" ),	// +0x368
	DEFINE_KEYFIELD( mySettings.m_bEnableGodRays, FIELD_BOOLEAN, "EnableGodRays" ),	// +0x374
	DEFINE_KEYFIELD( mySettings.m_fDensity, FIELD_FLOAT, "Density" ),	// +0x378
	DEFINE_KEYFIELD( mySettings.m_fWeight, FIELD_FLOAT, "Weight" ),	// +0x37c
	DEFINE_KEYFIELD( mySettings.m_fDecay, FIELD_FLOAT, "Decay" ),	// +0x380
	DEFINE_KEYFIELD( mySettings.m_fExposure, FIELD_FLOAT, "Exposure" ),	// +0x384
	DEFINE_KEYFIELD( mySettings.m_fDistFactor, FIELD_FLOAT, "DistFactor" ),	// +0x388
	DEFINE_KEYFIELD( mySettings.m_fDiskRadius, FIELD_FLOAT, "DiskRadius" ),	// +0x38c
	DEFINE_KEYFIELD( mySettings.m_fDiskInnerSizePercent, FIELD_FLOAT, "DiskInnerSizePercent" ),	// +0x390
	DEFINE_KEYFIELD( mySettings.m_tColorInner, FIELD_COLOR32, "ColorInner" ),	// +0x394
	DEFINE_KEYFIELD( mySettings.m_tColorOuter, FIELD_COLOR32, "ColorOuter" ),	// +0x398
	DEFINE_KEYFIELD( mySettings.m_tColorRays, FIELD_COLOR32, "ColorRays" ),	// +0x39c
	DEFINE_INPUTFUNC( FIELD_VOID, "InputApplySettings", InputApplySettings ),
END_DATADESC()

CGodRaysSettings::CGodRaysSettings()
{
	m_fTimeToChangeInSec = 0;
	m_nLightType = 0;
}

bool CGodRaysSettings::KeyValue( const char *szKeyName, const char *szValue )
{
	return BaseClass::KeyValue( szKeyName, szValue );
}

void CGodRaysSettings::InputApplySettings( inputdata_t &inputdata )
{
	CBaseEntity *pEntity = gEntList.FindEntityByName( NULL, STRING( m_szNameTarget ) );
	if ( !pEntity )
		return;

	switch ( m_nLightType )
	{
	case 0:
		if ( pEntity->ClassMatches( "newlight_dir" ) )
			static_cast< CNewLightDir * >( pEntity )->ChangeSettingsGodRays( this );
		else
			Msg( "ERROR - Entity Targeted by TargetName is not  NewDirLight. Invalid Class Type. " );
		break;
	case 1:
		if ( pEntity->ClassMatches( "newlight_point" ) )
			static_cast< CNewLightPoint * >( pEntity )->ChangeSettingsGodRays( this );
		else
			Msg( "ERROR - Entity Targeted by TargetName is not  NewPointLight. Invalid Class Type. " );
		break;
	default:
		Msg( "ERROR - INVALID Light Type." );
		break;
	}
}

//-----------------------------------------------------------------------------
// CNewLightsSettings
//-----------------------------------------------------------------------------
LINK_ENTITY_TO_CLASS( newLights_settings, CNewLightsSettings );	// sizeof 940

BEGIN_DATADESC( CNewLightsSettings )	// base CBaseEntity
	DEFINE_KEYFIELD( m_szNameTarget, FIELD_STRING, "TargetNewLightEntity" ),	// +0x370
	DEFINE_KEYFIELD( m_fTimeToChangeInSec, FIELD_FLOAT, "TransitionTime" ),	// +0x374
	DEFINE_KEYFIELD( m_nLightType, FIELD_INTEGER, "LightType" ),	// +0x36c
	DEFINE_KEYFIELD( mySettings.m_bEnabled, FIELD_BOOLEAN, "Enabled" ),	// +0x378
	DEFINE_KEYFIELD( mySettings.m_tColorAmbient, FIELD_COLOR32, "LightColorAmbient" ),	// +0x379
	DEFINE_KEYFIELD( mySettings.m_tColor, FIELD_COLOR32, "LightColor" ),	// +0x37d
	DEFINE_KEYFIELD( mySettings.m_iStyle, FIELD_INTEGER, "style" ),	// +0x384
	DEFINE_KEYFIELD( mySettings.m_fIntensity, FIELD_FLOAT, "Intensity" ),	// +0x388
	DEFINE_KEYFIELD( mySettings.m_fSpecMultiplier, FIELD_FLOAT, "SpecMultiplier" ),	// +0x38c
	DEFINE_KEYFIELD( mySettings.m_fRange, FIELD_FLOAT, "Range" ),	// +0x390
	DEFINE_KEYFIELD( mySettings.falloffQuadratic, FIELD_FLOAT, "falloffQuadratic" ),	// +0x394
	DEFINE_KEYFIELD( mySettings.falloffLinear, FIELD_FLOAT, "falloffLinear" ),	// +0x398
	DEFINE_KEYFIELD( mySettings.falloffConstant, FIELD_FLOAT, "falloffConstant" ),	// +0x39c
	DEFINE_KEYFIELD( mySettings.phi, FIELD_FLOAT, "phi" ),	// +0x3a0
	DEFINE_KEYFIELD( mySettings.theta, FIELD_FLOAT, "theta" ),	// +0x3a4
	DEFINE_KEYFIELD( mySettings.angularFallOff, FIELD_FLOAT, "angularFallOff" ),	// +0x3a8
	DEFINE_INPUTFUNC( FIELD_VOID, "InputApplySettings", InputApplySettings ),
END_DATADESC()

CNewLightsSettings::CNewLightsSettings()
{
	m_fTimeToChangeInSec = 0;
	m_nLightType = 1;
	m_iUnknown368 = 0;
}

bool CNewLightsSettings::KeyValue( const char *szKeyName, const char *szValue )
{
	return BaseClass::KeyValue( szKeyName, szValue );
}

void CNewLightsSettings::InputApplySettings( inputdata_t &inputdata )
{
	if ( m_szNameTarget == NULL_STRING )
		return;

	CBaseEntity *pEntity = NULL;
	while ( ( pEntity = gEntList.FindEntityByName( pEntity, m_szNameTarget, this ) ) != NULL )
	{
		switch ( m_nLightType )
		{
		case 0:
			if ( pEntity->ClassMatches( "newlight_point" ) )
			{
				CNewLightPoint *pLight = dynamic_cast< CNewLightPoint * >( pEntity );
				if ( pLight )
					pLight->ChangeSettingsLight( this );
			}
			else
			{
				Msg( "ERROR - Entity Targeted by TargetName is not  NewPointLight. Invalid Class Type. " );
			}
			break;
		case 1:
			if ( pEntity->ClassMatches( "newlight_spot" ) )
			{
				CNewLightSpot *pLight = dynamic_cast< CNewLightSpot * >( pEntity );
				if ( pLight )
					pLight->ChangeSettingsLight( this );
			}
			else
			{
				Msg( "ERROR - Entity Targeted by TargetName is not  NewSpotLight. Invalid Class Type. " );
			}
			break;
		default:
			Msg( "ERROR - INVALID Light Type." );
			break;
		}
	}
}

//-----------------------------------------------------------------------------
// CNewLightsSpawner
//-----------------------------------------------------------------------------
LINK_ENTITY_TO_CLASS( newLights_Spawner, CNewLightsSpawner );	// sizeof 932

IMPLEMENT_SERVERCLASS_ST( CNewLightsSpawner, DT_NewLightSpawner )
	SendPropInt( SENDINFO( m_nLightType ) ),	// +0x368
	SendPropInt( SENDINFO( m_nNumLights ) ),	// +0x36c
	SendPropInt( SENDINFO( m_nNumLightsInRow ) ),	// +0x370
	SendPropFloat( SENDINFO( m_fLightRange ) ),	// +0x374
	SendPropFloat( SENDINFO( m_fLightIntensity ) ),	// +0x378
	SendPropFloat( SENDINFO( m_fRowSpacing ) ),	// +0x37c
	SendPropFloat( SENDINFO( m_fColSpacing ) ),	// +0x380
	SendPropBool( SENDINFO( m_bRandomColor ) ),	// +0x384
	SendPropInt( SENDINFO( m_tColor ), 32, SPROP_UNSIGNED, SendProxy_Color32ToInt32 ),	// +0x385
	SendPropVector( SENDINFO( m_vecSpawnDir_Forward ) ),	// +0x38c netvar_flags=1
	SendPropVector( SENDINFO( m_vecSpawnDir_Right ) ),	// +0x398 netvar_flags=1
END_SEND_TABLE()

BEGIN_DATADESC( CNewLightsSpawner )	// base CBaseEntity
	DEFINE_KEYFIELD( m_nLightType, FIELD_INTEGER, "LightType" ),	// +0x368
	DEFINE_KEYFIELD( m_nNumLights, FIELD_INTEGER, "NumLights" ),	// +0x36c
	DEFINE_KEYFIELD( m_nNumLightsInRow, FIELD_INTEGER, "NumLightsInRow" ),	// +0x370
	DEFINE_KEYFIELD( m_fLightRange, FIELD_FLOAT, "LightRange" ),	// +0x374
	DEFINE_KEYFIELD( m_fLightIntensity, FIELD_FLOAT, "LightIntensity" ),	// +0x378
	DEFINE_KEYFIELD( m_fRowSpacing, FIELD_FLOAT, "RowSpaceing" ),	// +0x37c
	DEFINE_KEYFIELD( m_fColSpacing, FIELD_FLOAT, "ColSpacing" ),	// +0x380
	DEFINE_KEYFIELD( m_bRandomColor, FIELD_BOOLEAN, "RandomColor" ),	// +0x384
	DEFINE_KEYFIELD( m_tColor, FIELD_COLOR32, "LightColor" ),	// +0x385
	DEFINE_KEYFIELD( m_vecSpawnDir_Forward, FIELD_VECTOR, "SpawnDir_Forward" ),	// +0x38c
	DEFINE_KEYFIELD( m_vecSpawnDir_Right, FIELD_VECTOR, "SpawnDir_Right" ),	// +0x398
END_DATADESC()

CNewLightsSpawner::CNewLightsSpawner()
{
	m_nLightType = 0;
	m_nNumLights = 0;
	m_nNumLightsInRow = 0;
	m_fLightRange = 100.0f;
	m_fLightIntensity = 1000.0f;
	m_fRowSpacing = 100.0f;
	m_fColSpacing = 100.0f;
	m_bRandomColor = true;
	m_tColor.Init( 255, 255, 255 );
	m_vecSpawnDir_Forward = Vector( 1, 0, 0 );
	m_vecSpawnDir_Right = Vector( 0, 1, 0 );
}

//-----------------------------------------------------------------------------
// CNewRendererSettings
//-----------------------------------------------------------------------------
LINK_ENTITY_TO_CLASS( newlights_gbuffersettings, CNewRendererSettings );	// sizeof 888

IMPLEMENT_SERVERCLASS_ST( CNewRendererSettings, DT_NewLightRendererSettings )
	SendPropInt( SENDINFO( m_nNerf4Ways ) ),	// +0x368
	SendPropInt( SENDINFO( m_nDisableGbufferOnSecondaryCams ) ),	// +0x36c
	SendPropInt( SENDINFO( m_nDisableGbufferOnRefractions ) ),	// +0x370
	SendPropInt( SENDINFO( m_nDisableGbufferOnReflections ) ),	// +0x374
END_SEND_TABLE()

BEGIN_DATADESC( CNewRendererSettings )	// base CBaseEntity
	DEFINE_KEYFIELD( m_nNerf4Ways, FIELD_INTEGER, "Enable4WaysFastPath" ),	// +0x368
	DEFINE_KEYFIELD( m_nDisableGbufferOnSecondaryCams, FIELD_INTEGER, "DisableGbufferOnSecondaryCams" ),	// +0x36c
	DEFINE_KEYFIELD( m_nDisableGbufferOnRefractions, FIELD_INTEGER, "DisableGbufferOnRefractions" ),	// +0x370
	DEFINE_KEYFIELD( m_nDisableGbufferOnReflections, FIELD_INTEGER, "DisableGbufferOnReflections" ),	// +0x374
END_DATADESC()

CNewRendererSettings::CNewRendererSettings()
{
	m_nNerf4Ways = 1;
	m_nDisableGbufferOnSecondaryCams = 0;
	m_nDisableGbufferOnRefractions = 0;
	m_nDisableGbufferOnReflections = 0;
}
