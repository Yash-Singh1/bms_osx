//========= Copyright Crowbar Collective, All rights reserved. ============//
//
// Purpose: Black Mesa's deferred renderer: gbuffer lights, shadow maps and the
//			pools of code-created (dynamic) point and spot lights.
//
//=============================================================================//

#include "cbase.h"
#include "newrenderer.h"
#include "c_newlights.h"
#include "materialsystem/imaterialsystem.h"
#include "materialsystem/imaterialsystemhardwareconfig.h"
#include "materialsystem/imaterial.h"
#include "materialsystem/itexture.h"
#include "bitmap/imageformat.h"
#include "tier2/tier2.h"
#include "filesystem.h"
#include "mathlib/camera.h"
#include "tier0/vprof.h"
#include "viewrender.h"
#include "baseviewmodel_shared.h"
#include "c_env_cascade_light.h"

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

ConVar nr_debug_shadow_render_internal_disable( "nr_debug_shadow_render_internal_disable", "0", FCVAR_CHEAT, "" );
ConVar nr_dev_lights_quality_override( "nr_dev_lights_quality_override", "0", 0, "0-1" );
ConVar nr_dev_gb_debug_type( "nr_dev_gb_debug_type", "4", 0, "(0-4)  0:DepthOnly 1:GBuffer_Fast 2:GBuffer_Fast2 3:GBuffer_Fast3 4:Gbuffer_Slow", true, 0.0f, true, 4.0f );
ConVar nr_dev_gb_quality( "nr_dev_gb_quality", "2", 0, "(0-2)", true, 0.0f, true, 2.0f );
ConVar nr_dev_lb_quality( "nr_dev_lb_quality", "1", 0, "(0-2)", true, 0.0f, true, 2.0f );
ConVar nr_gbuffer_for_secondary_cams_enabled( "nr_gbuffer_for_secondary_cams_enabled", "1", 0 );
ConVar nr_gbuffer_for_secondary_cams_quality( "nr_gbuffer_for_secondary_cams_quality", "-1", 0, "-1:Auto 0: POTATO 1: Low 2: Medium 3: High 4:VeryHigh 5:INSANE 6:DevOnly(UnCompressed)", true, -1.0f, true, 6.0f );
ConVar nr_gbuffer_for_reflection_enabled( "nr_gbuffer_for_reflection_enabled", "1", 0 );
ConVar nr_gbuffer_for_refraction_enabled( "nr_gbuffer_for_refraction_enabled", "1", 0 );
ConVar nr_lights_active( "nr_lights_active", "847", FCVAR_HIDDEN );
ConVar nr_lights_quality( "nr_lights_quality", "4", FCVAR_ARCHIVE, "0: POTATO 1: Low 2: Medium 3: High 4:VeryHigh 5:INSANE 6:DevOnly(UnCompressed)", true, 0.0f, true, 6.0f );
ConVar nr_allow_hammer_nerfs( "nr_allow_hammer_nerfs", "0", 0, "0:OFF 1:ON 2:FORCED" );
ConVar nr_allow_hammer_nerfs_4ways( "nr_allow_hammer_nerfs_4ways", "1", 0, "0:OFF 1:ON 2:FORCED" );
ConVar nr_fps_spam( "nr_fps_spam", "0", 0, "DevOnly Perf Numbers aren't Accurate" );
ConVar nr_shadow_active( "nr_shadow_active", "666", FCVAR_HIDDEN );
ConVar nr_shadow_quality( "nr_shadow_quality", "4", FCVAR_ARCHIVE, "0: OFF 1: POTATO 2: Low 3: Medium 4: High", true, 0.0f, true, 4.0f );
ConVar nr_shadow_res( "nr_shadow_res", "0", FCVAR_ARCHIVE, "0: High 1: Medium 2: Low 3: POTATO", true, 0.0f, true, 3.0f );
ConVar nr_shadow_res_dkvk( "nr_shadow_res_dkvk", "0", 0, "0" );
ConVar nr_shadow_filter_quality( "nr_shadow_filter_quality", "2", FCVAR_ARCHIVE, "0: Low 1: Medium 2: High 3: INSANE ", true, 0.0f, true, 3.0f );
ConVar nr_shadow_rad_Low( "nr_shadow_rad_Low", "1.0", FCVAR_ARCHIVE );
ConVar nr_shadow_rad_Med( "nr_shadow_rad_Med", "1.5", FCVAR_ARCHIVE );
ConVar nr_shadow_rad_High( "nr_shadow_rad_High", "2.0", FCVAR_ARCHIVE );
ConVar nr_shadow_rad_override( "nr_shadow_rad_override", "0", 0 );
ConVar nr_shadow_rad_radius( "nr_shadow_rad_radius", "1.0", 0 );
ConVar nr_shadow_biasoverwrite_generic( "nr_shadow_biasoverwrite_generic", "1", FCVAR_CHEAT );
ConVar nr_shadow_biasoverwrite_flashlight( "nr_shadow_biasoverwrite_flashlight", "0", FCVAR_CHEAT );
ConVar nr_shadow_biasnormaloffset( "nr_shadow_biasnormaloffset", "1.375", FCVAR_CHEAT );
ConVar nr_shadow_biasdepth( "nr_shadow_biasdepth", "28.0", FCVAR_CHEAT );
ConVar nr_shadow_biasslope( "nr_shadow_biasslope", "4.0", FCVAR_CHEAT );
ConVar nr_shadow_nearz_overrite( "nr_shadow_nearz_overrite", "-1.0", 0, "If the value of this convar is >0 it will overrite nearZ for shadowed lights." );
ConVar nr_shadow_farz_limit( "nr_shadow_farz_limit", "-1.0", 0, "Limit the far plane of shadow maps. A negative value disables the limit." );
ConVar nr_shadow_farz_overrite( "nr_shadow_farz_overrite", "-1.0", 0, "If the value of this convar is >0 it will overrite farZ for shadowed lights." );
ConVar nr_shadow_fov_overrite( "nr_shadow_fov_overrite", "-1.0", 0, "If the value of this convar is >0 it will overrite FOV for shadowed lights." );
ConVar nr_shadow_max_passes_per_frame( "nr_shadow_max_passes_per_frame", "16", 0, "Max number of total shadow maps ( static / stationary / dynamic ) that can be updated in single frame. \n Normally this should happen only on 2nd frame after level load Or When new shadowed lights are spawned." );
ConVar nr_debug_shadow_print_indices_assignment( "nr_debug_shadow_print_indices_assignment", "0", 0 );
ConVar nr_debug_lights_mesh( "nr_debug_lights_mesh", "0", 0 );
ConVar nr_debug_lights_mesh_fullscreen( "nr_debug_lights_mesh_fullscreen", "0", 0 );
ConVar nr_debug_light_mesh_volumesize_large( "nr_debug_light_mesh_volumesize_large", "0", 0 );
ConVar nr_lights_vol_check_threshold( "nr_lights_vol_check_threshold", "10", 0 );
ConVar nr_lights_procedural_enable_lights_priority_check( "nr_lights_procedural_enable_lights_priority_check", "1", 0, "If Enabled all the code based procedural lights will go through priority based check before adding to renderqueue" );
ConVar nr_lights_procedural_disable_all_lights( "nr_lights_procedural_disable_all_lights", "0", 0, "Disable All code based procedural lights. This shouldn't not effect visibility in game." );
ConVar gb_flashlight_shadow_enabled( "gb_flashlight_shadow_enabled", "1", 0 );
ConVar mat_unlock_gfx_highend_unsupported( "mat_unlock_gfx_highend_unsupported", "0", FCVAR_ARCHIVE, "When enabled this convar will unlock extreme graphics options.There will be a significant FPS drop when running game on ULTRA or INSANE configs. \n Game will consume upto 3 gigs of VRAM when some of the extreme graphics options have been enabled. \n These high end graphics config options are not officially supported. \n Don't enable  this unless you have at least 3.5 GHZ quad core CPU with GTX 1080. \n These options are mainly for debugging and modders. \n" );
ConVar mat_unlock_gfx_potato( "mat_unlock_gfx_potato", "0", FCVAR_ARCHIVE, "if enabled, UI displays potato options." );
ConVar nr_debug_cull_deferred_lights( "nr_debug_cull_deferred_lights", "1", 0 );
ConVar nr_debug_cull_deferred_code_lights_via_bsp( "nr_debug_cull_deferred_code_lights_via_bsp", "1", 0 );

CNewRenderer g_NewRenderer;

CON_COMMAND_F( nr_lights_info, "Shows Deferred system info", 0 )
{
	g_NewRenderer.PrintInfo();
}

ConVar gb_point_debug_enabled( "gb_point_debug_enabled", "0", 0 );
ConVar gb_point_Pos( "gb_point_Pos", "0 0 200", 0 );
ConVar gb_point_Range( "gb_point_Range", "1000", 0 );
ConVar gb_point_ColAmbient( "gb_point_ColAmbient", "0 0 0", 0 );
ConVar gb_point_Col( "gb_point_Col", "1 1 1", 0 );
ConVar gb_point_Intensity( "gb_point_Intensity", "5000", 0 );
ConVar gb_point_SpecMul( "gb_point_SpecMul", "1", 0 );
ConVar gb_point_shadow_debug_enabled( "gb_point_shadow_debug_enabled", "0", 0 );
ConVar gb_point_shadow_biasdepth( "gb_point_shadow_biasdepth", "0.0002", 0 );
ConVar gb_point_shadow_bias_slope( "gb_point_shadow_bias_slope", "0.2", 0 );
ConVar gb_point_shadow_bias_normal( "gb_point_shadow_bias_normal", "1", 0 );
ConVar gb_point_shadow_nearZ( "gb_point_shadow_nearZ", "1", 0 );
ConVar gb_point_shadow_lod( "gb_point_shadow_lod", "2", 0, "0:LOW 1:MED 2:HIGH" );
ConVar gb_spot_debug_enabled( "gb_spot_debug_enabled", "0", 0 );
ConVar gb_spot_Pos( "gb_spot_Pos", "650 -400 100", 0 );
ConVar gb_spot_Range( "gb_spot_Range", "2000", 0 );
ConVar gb_spot_ColAmbient( "gb_spot_ColAmbient", "0 0 0", 0 );
ConVar gb_spot_Col( "gb_spot_Col", "255 255 255", 0 );
ConVar gb_spot_Intensity( "gb_spot_Intensity", "5000", 0 );
ConVar gb_spot_SpecMul( "gb_spot_SpecMul", "1", 0 );
ConVar gb_spot_dir( "gb_spot_dir", "1 0 0", 0 );
ConVar gb_spot_phi( "gb_spot_phi", "60", 0 );
ConVar gb_spot_theta( "gb_spot_theta", "30", 0 );
ConVar gb_spot_angular( "gb_spot_angular", "2", 0 );
ConVar gb_spot_oldfalloff_override( "gb_spot_oldfalloff_override", "0", 0 );
ConVar gb_spot_oldfalloff_quad( "gb_spot_oldfalloff_quad", "0", 0 );
ConVar gb_spot_oldfalloff_linear( "gb_spot_oldfalloff_linear", "150", 0 );
ConVar gb_spot_oldfalloff_const( "gb_spot_oldfalloff_const", "0", 0 );
ConVar gb_spot_shadow_debug_enabled( "gb_spot_shadow_debug_enabled", "1", 0 );
ConVar gb_spot_shadow_biasdepth( "gb_spot_shadow_biasdepth", "0.0002", 0 );
ConVar gb_spot_shadow_bias_slope( "gb_spot_shadow_bias_slope", "0.2", 0 );
ConVar gb_spot_shadow_bias_normal( "gb_spot_shadow_bias_normal", "1", 0 );
ConVar gb_spot_shadow_nearZ( "gb_spot_shadow_nearZ", "1", 0 );
ConVar gb_spot_shadow_lod( "gb_spot_shadow_lod", "2", 0, "0:LOW 1:MED 2:HIGH" );
ConVar gb_spot_shadow_fov( "gb_spot_shadow_fov", "0", 0, "" );
ConVar gb_spot_angles_override( "gb_spot_angles_override", "9", 0 );
ConVar gb_spot_angles( "gb_spot_angles", "12.812799 131.102448 0.000000", 0 );
ConVar gb_flashlight_PosX( "gb_flashlight_PosX", "5", 0 );
ConVar gb_flashlight_PosY( "gb_flashlight_PosY", "-10.0", 0 );
ConVar gb_flashlight_PosZ( "gb_flashlight_PosZ", "0", 0 );
ConVar gb_flashlight_PosX_Crouch( "gb_flashlight_PosX_Crouch", "5", 0 );
ConVar gb_flashlight_PosY_Crouch( "gb_flashlight_PosY_Crouch", "-10.0", 0 );
ConVar gb_flashlight_PosZ_Crouch( "gb_flashlight_PosZ_Crouch", "0", 0 );
ConVar gb_flashlight_Range( "gb_flashlight_Range", "2500", 0 );
ConVar gb_flashlight_ColAmbient( "gb_flashlight_ColAmbient", "0 0 0", 0 );
ConVar gb_flashlight_Col( "gb_flashlight_Col", "240 255 255", 0 );
ConVar gb_flashlight_Intensity( "gb_flashlight_Intensity", "2.5", 0 );
ConVar gb_flashlight_SpecMul( "gb_flashlight_SpecMul", "0.8", 0 );
ConVar gb_flashlight_phi( "gb_flashlight_phi", "80", 0 );
ConVar gb_flashlight_theta( "gb_flashlight_theta", "0", 0 );
ConVar gb_flashlight_angular( "gb_flashlight_angular", "2", 0 );
ConVar gb_flashlight_oldfalloff_quad( "gb_flashlight_oldfalloff_quad", "0", 0 );
ConVar gb_flashlight_oldfalloff_linear( "gb_flashlight_oldfalloff_linear", "20000", 0 );
ConVar gb_flashlight_oldfalloff_const( "gb_flashlight_oldfalloff_const", "40000", 0 );
ConVar gb_flashlight_shadow_biasdepth( "gb_flashlight_shadow_biasdepth", "56.0", FCVAR_CHEAT );
ConVar gb_flashlight_shadow_bias_slope( "gb_flashlight_shadow_bias_slope", "12.0", FCVAR_CHEAT );
ConVar gb_flashlight_shadow_bias_normal( "gb_flashlight_shadow_bias_normal", "1.75", FCVAR_CHEAT );
ConVar gb_flashlight_shadow_nearZ( "gb_flashlight_shadow_nearZ", "2", 0 );
ConVar gb_flashlight_shadow_fov( "gb_flashlight_shadow_fov", "0", 0, "" );
ConVar gb_flashlight_shadow_radius( "gb_flashlight_shadow_radius", "50", 0, "" );
ConVar gb_flashlight_angles_override( "gb_flashlight_angles_override", "0", 0 );
ConVar gb_flashlight_angles( "gb_flashlight_angles", "0 -1 0.2", 0 );
ConVar gb_flashlight_dir( "gb_flashlight_dir", "1 0 0", 0 );
ConVar gb_flashlight_enabled( "gb_flashlight_enabled", "0", 0 );
ConVar gb_flashlight_debug_mode( "gb_flashlight_debug_mode", "1", 0, "0 - 2" );
ConVar gb_flashlight_pos( "gb_flashlight_pos", "155 -420 8", 0, "Exact world position of flashlight. Will only be used when debug mode is set to 2" );
ConVar gb_r_flashlight_ladderdist( "gb_r_flashlight_ladderdist", "40.0", FCVAR_CHEAT );
ConVar gb_r_flashlight_tracedistcutoff( "gb_r_flashlight_tracedistcutoff", "128", FCVAR_CHEAT );
ConVar gb_r_flashlight_backtraceoffset( "gb_r_flashlight_backtraceoffset", "0.4", FCVAR_CHEAT );
ConVar gb_point_spawn100_mode_xfire( "gb_point_spawn100_mode_xfire", "0", 0 );

static bool s_bSpawnedLights;
static newCodeLight_Point_t *s_pSpawnedLights[100];

CON_COMMAND_F( gb_point_spawn100_remove, "Remove lots of point lights\n", FCVAR_CHEAT )
{
	int nIdx = 0;
	for ( int i = 0; i < 10; i++ )
	{
		for ( int j = 0; j < 10; j++ )
		{
			g_NewRenderer.RemoveCodeLight( s_pSpawnedLights[nIdx] );
			g_NewRenderer.FreeCodePointLight( s_pSpawnedLights[nIdx] );
			s_pSpawnedLights[nIdx] = NULL;
			nIdx++;
		}
	}
	s_bSpawnedLights = false;
}

static void gb_point_spawn100( const CCommand &args );
static ConCommand gb_point_spawn100_command( "gb_point_spawn100", gb_point_spawn100, "spawns lots of point lights\n", FCVAR_CHEAT );

static bool s_bSpawnedLights2;
static newCodeLight_Point_t *s_pSpawnedLights2[100];

CON_COMMAND_F( gb_point_spawn100_remove2, "Remove lots of point lights\n", FCVAR_CHEAT )
{
	int nIdx = 0;
	for ( int i = 0; i < 10; i++ )
	{
		for ( int j = 0; j < 10; j++ )
		{
			g_NewRenderer.RemoveCodeLight( s_pSpawnedLights2[nIdx] );
			g_NewRenderer.FreeCodePointLight( s_pSpawnedLights2[nIdx] );
			s_pSpawnedLights2[nIdx] = NULL;
			nIdx++;
		}
	}
	s_bSpawnedLights2 = false;
}

static void gb_point_spawn1002( const CCommand &args );
static ConCommand gb_point_spawn1002_command( "gb_point_spawn1002", gb_point_spawn1002, "spawns lots of point lights\n", FCVAR_CHEAT );

static void nr_debug_print_shadow_slots_info( const CCommand &args );
static ConCommand nr_debug_print_shadow_slots_info_command( "nr_debug_print_shadow_slots_info", nr_debug_print_shadow_slots_info, "Prints the status of all shadow map slots in console \n", FCVAR_CHEAT );

static const char *s_pszLightStyles[] =
{
	"m",
	"mmnmmommommnonmmonqnmmo",
	"abcdefghijklmnopqrstuvwxyzyxwvutsrqponmlkjihgfedcba",
	"mmmmmaaaaammmmmaaaaaabcdefgabcdefg",
	"mamamamamama",
	"jklmnopqrstuvwxyzyxwvutsrqponmlkj",
	"nmonqnmomnmomomno",
	"mmmaaaabcdefgmmmmaaaammmaamm",
	"mmmaaammmaaammmabcdefaaaammmmabcdefmmmaaaa",
	"aaaaaaaazzzzzzzz",
	"mmamammmmammamamaaamammma",
	"abcdefghijklmnopqrrqponmlkjihgfedcba",
	"mmnnmmnnnmmnn",
};

static int ShadowFaceUpdateCountCompare( newLightShadowFace_t * const *ppA, newLightShadowFace_t * const *ppB )
{
	return ( (*ppA)->m_nUpdateCount > (*ppB)->m_nUpdateCount ) ? -1 : 1;
}

CNewRenderer::~CNewRenderer()
{
	m_bUnknown416 = false;
}

static void nr_debug_print_shadow_slots_info( const CCommand &args )
{
	Msg( "\n ************* SHADOW MAP SLOTS INFO - Advance MODE ******************** \n" );
	for ( int i = 0; i < g_NewRenderer.m_PointLights.Count(); i++ )
	{
		newLightPoint_t *pLight = g_NewRenderer.m_PointLights[i];
		const char *pszName = "No_name_PointL";
		if ( pLight->m_pOwner )
#ifdef _MSC_VER
			pszName = (const char *)pLight->m_pOwner + 0x1054;
#elif defined( PLATFORM_64BITS )
		{
			C_NewLightPoint *pPoint = dynamic_cast< C_NewLightPoint * >( pLight->m_pOwner );
			if ( pPoint )
				pszName = pPoint->lightName;
		}
#else
#line 234
			pszName = (const char *)pLight->m_pOwner + 0x1040;
#endif
		Msg( "\nPoint(%d) ShadowEnabled( %d, %d, %d, %d, %d, %d ), ShadowNums - %d, %d, %d, %d, %d, %d, Name- %s(%g, %g, %g)", i,
			pLight->m_Faces[0].m_nShadowType > NEWLIGHT_SHADOW_NONE, pLight->m_Faces[1].m_nShadowType > NEWLIGHT_SHADOW_NONE,
			pLight->m_Faces[2].m_nShadowType > NEWLIGHT_SHADOW_NONE, pLight->m_Faces[3].m_nShadowType > NEWLIGHT_SHADOW_NONE,
			pLight->m_Faces[4].m_nShadowType > NEWLIGHT_SHADOW_NONE, pLight->m_Faces[5].m_nShadowType > NEWLIGHT_SHADOW_NONE,
			pLight->m_Faces[0].m_nIndex, pLight->m_Faces[1].m_nIndex, pLight->m_Faces[2].m_nIndex,
			pLight->m_Faces[3].m_nIndex, pLight->m_Faces[4].m_nIndex, pLight->m_Faces[5].m_nIndex,
			pszName,
			pLight->m_vecOrigin.x, pLight->m_vecOrigin.y, pLight->m_vecOrigin.z );
	}
	Msg( "\n\n" );
	for ( int i = 0; i < g_NewRenderer.m_SpotLights.Count(); i++ )
	{
		newLightSpot_t *pLight = g_NewRenderer.m_SpotLights[i];
		const char *pszName = "No_name_PointL";
		if ( pLight->m_pOwner )
#ifdef _MSC_VER
			pszName = (const char *)pLight->m_pOwner + 0xd14;
#elif defined( PLATFORM_64BITS )
		{
			C_NewLightSpot *pSpot = dynamic_cast< C_NewLightSpot * >( pLight->m_pOwner );
			if ( pSpot )
				pszName = pSpot->lightName;
		}
#else
#line 254
			pszName = (const char *)pLight->m_pOwner + 0xd00;
#endif
		Msg( "\nSpot(%d) ShadowsEnabled( %d ), ShadowIndices - %d, Name- %s(%g, %g, %g)", i,
			pLight->m_Face.m_nShadowType > NEWLIGHT_SHADOW_NONE, pLight->m_Face.m_nIndex,
			pszName,
			pLight->m_vecOrigin.x, pLight->m_vecOrigin.y, pLight->m_vecOrigin.z );
	}
	Msg( "\n ******************************************************** \n\n" );
	Msg( "\n ************* SHADOW MAP SLOTS INFO ******************** \n" );
	Msg( "\nShadowMap Atlas Size - %d X %d", g_NewRenderer.m_nShadowAtlasWidth, g_NewRenderer.m_nShadowAtlasHeight );
	Msg( "\nShadowMapSlots FREE High %d out of 48", g_NewRenderer.m_FreeShadowSlotsHigh.Count() );
	Msg( "\nShadowMapSlots FREE Medium %d out of 48", g_NewRenderer.m_FreeShadowSlotsMedium.Count() );
	Msg( "\nShadowMapSlots FREE Low %d out of 47 \n", g_NewRenderer.m_FreeShadowSlotsLow.Count() );
	Msg( "\n ******************************************************** \n" );
}

bool CNewRenderer::Init()
{
	DevMsg( "CNewRenderer::Init\n" );
	return true;
}

void CNewRenderer::PostInit()
{
	DevMsg( "CNewRenderer::PostInit\n" );
}

void CNewRenderer::LevelInitPreEntity()
{
	DevMsg( "CNewRenderer::LevelInitPreEntity\n" );

	CMatRenderContextPtr pRenderContext( materials );
	if ( pRenderContext )
	{
		SetupRendererCaps();
		if ( m_bUnknown40c )
			SetupDeferredLighting();
		if ( !m_bUnknown40a )
			SetupShadowAtlas();

		m_bUnknown416 = true;
		materials->ReEnableRenderTargetAllocation_IRealizeIfICallThisAllTexturesWillBeUnloadedAndLoadTimeWillSufferHorribly();
		materials->BeginRenderTargetAllocation();
		InitCustomRenderTargets( materials );
		InitShadowRenderTargets( materials );
		materials->EndRenderTargetAllocation();
		materials->FinishRenderTargetAllocation();
		m_bUnknown408 = true;
	}
	else
	{
		m_bUnknown40c = false;
	}
}

void CNewRenderer::LevelInitPostEntity()
{
	DevMsg( "CNewRenderer::LevelInitPostEntity\n" );
}

void CNewRenderer::LevelShutdownPreEntity()
{
	DevMsg( "CNewRenderer::LevelShutdownPreEntity\n" );
}

void CNewRenderer::Shutdown()
{
	DevMsg( "CNewRenderer::Shutdown\n" );
}

float CNewRenderer::GetLightStyleValue( int nStyle )
{
	const char *pszStyle = s_pszLightStyles[nStyle];
	int nLength = strlen( pszStyle );
	return ( pszStyle[(int)( gpGlobals->curtime * 10.0f ) % nLength] - 'a' ) * ( 1.0f / 12.0f );
}

#ifndef _MSC_VER
FORCEINLINE float GetDebugLightStyleValueInline( int nStyle )
{
	static ConVarRef nr_debug_force_lightstyle_custom_string( "nr_debug_force_lightstyle_custom_string" );
	const char *pszStyle = s_pszLightStyles[nStyle];
	if ( nStyle >= 13 )
	{
		pszStyle = nr_debug_force_lightstyle_custom_string.GetString();
	}
	int nLength = strlen( pszStyle );
	return ( pszStyle[(int)( gpGlobals->curtime * 10.0f ) % nLength] - 'a' ) * ( 1.0f / 12.0f );
}
#endif

#ifndef _MSC_VER
__attribute__((noinline))
#endif
float CNewRenderer::GetDebugLightStyleValue( int nStyle )
{
#ifndef _MSC_VER
	return GetDebugLightStyleValueInline( nStyle );
#else
	static ConVarRef nr_debug_force_lightstyle_custom_string( "nr_debug_force_lightstyle_custom_string" );
	const char *pszStyle = s_pszLightStyles[nStyle];
	if ( nStyle >= 13 )
	{
		pszStyle = nr_debug_force_lightstyle_custom_string.GetString();
	}
	int nLength = strlen( pszStyle );
	return ( pszStyle[(int)( gpGlobals->curtime * 10.0f ) % nLength] - 'a' ) * ( 1.0f / 12.0f );
#endif
}

void CNewRenderer::ResetLightLists()
{
	memset( &m_GBufferState, 0, sizeof( m_GBufferState ) );
	m_bUnknown408 = false;
	m_bUnknown416 = false;
	m_bUnknown40c = false;
	m_bShadowsEnabled = false;
	m_ShadowUpdateQueue.RemoveAll();
	for ( int i = 0; i < 4; i++ )
	{
		m_VisiblePointLights0[i].RemoveAll();
		m_VisibleSpotLights0[i].RemoveAll();
		m_VisiblePointLights1[i].RemoveAll();
		m_VisibleSpotLights1[i].RemoveAll();
	}
	m_PointLights.RemoveAll();
	m_SpotLights.RemoveAll();
	m_PointLightList0.RemoveAll();
	m_SpotLightList0.RemoveAll();
	m_PointLightList1.RemoveAll();
	m_SpotLightList1.RemoveAll();
	m_PointLightList2.RemoveAll();
	m_SpotLightList2.RemoveAll();
	m_FreeCodePointLights.RemoveAll();
	m_FreeCodeSpotLights.RemoveAll();
	m_FreeShadowSlotsHigh.RemoveAll();
	m_FreeShadowSlotsMedium.RemoveAll();
	m_FreeShadowSlotsLow.RemoveAll();
}

void CNewRenderer::EnableGBuffer()
{
	m_GBufferState.m_bEnabled = true;
	CMatRenderContextPtr pRenderContext( materials );
	pRenderContext->SetGBufferState( m_GBufferState );
}

void CNewRenderer::DisableGBuffer()
{
	m_GBufferState.m_bEnabled = false;
	CMatRenderContextPtr pRenderContext( materials );
	pRenderContext->SetGBufferState( m_GBufferState );
}

QAngle GetCubeFaceAngles( int nFace )
{
	switch ( nFace )
	{
	case 0:
		return QAngle( 0.0f, 0.0f, 0.0f );
	case 1:
		return QAngle( 0.0f, 180.0f, 0.0f );
	case 2:
		return QAngle( 0.0f, 90.0f, 0.0f );
	case 3:
		return QAngle( 0.0f, -90.0f, 0.0f );
	case 4:
		return QAngle( -90.0f, 0.0f, 0.0f );
	case 5:
		return QAngle( 90.0f, 0.0f, 0.0f );
	default:
		return QAngle( 0.0f, 0.0f, 0.0f );
	}
}

void GetNewStyleAttenuation( float fFiftyPercentDistance, float fZeroPercentDistance, float *pAttenuation1, float *pAttenuation2, float *pAttenuation0 )
{
	// new style storing 50% and 0% distances
	float d50=fFiftyPercentDistance;
	float d0=fZeroPercentDistance;
	if (d0<d50)
	{
		// !!warning in lib code???!!!
		Warning("light has _fifty_percent_distance of %f but no zero_percent_distance\n",d50);
		d0=2.0*d50;
	}
	float a=0,b=1,c=0;
	if (! SolveInverseQuadraticMonotonic(0,1.0,d50,2.0,d0,256.0,a,b,c))
	{
		Warning("can't solve quadratic for light %f %f\n",d50,d0);
	}
	float v50=c+d50*(b+d50*a);
	float scale=2.0/v50;
	a*=scale;
	b*=scale;
	c*=scale;
	*pAttenuation2=a;
	*pAttenuation1=b;
	*pAttenuation0=c;
}

void CNewRenderer::SetupRendererCaps()
{
	m_FlashlightAxesUpdate = Throttle_t( 0.0625f );
	m_flFlashlightSpeedPrev = 0;
	m_flFlashlightSpeedTarget = 0;
	m_FlashlightSpeedUpdate = Throttle_t( 0.25f );
	m_pLightPresets = NULL;
	m_bUnknownd8bc4 = true;
	memset( &m_GBufferState, 0, sizeof( m_GBufferState ) );
	m_bUnknown408 = false;
	m_bUnknown409 = false;
	m_bUnknown40a = false;
	m_bLightMeshesReady = false;
	m_bUnknown40c = ( nr_lights_active.GetInt() == 847 );
	m_bShadowRenderTargetsReady = false;
	m_bShadowsEnabled = m_bUnknown40c && ( nr_shadow_active.GetInt() == 666 );
	m_bUnknown416 = false;

	int nQuality = nr_lights_quality.GetInt();
	if ( nQuality < 2 )
		nQuality = 2;
	if ( nQuality > 5 )
		nQuality = 5;
	if ( !nr_dev_lights_quality_override.GetBool() )
	{
		if ( nQuality == 2 )
		{
			nr_dev_gb_debug_type.SetValue( 3 );
			nr_dev_gb_quality.SetValue( 0 );
			nr_dev_lb_quality.SetValue( 0 );
		}
		else
		{
			nr_dev_gb_debug_type.SetValue( 4 );
			switch ( nQuality )
			{
			case 3:
				nr_dev_gb_quality.SetValue( 1 );
				nr_dev_lb_quality.SetValue( 1 );
				break;
			case 4:
			case 5:
			default:
				nr_dev_gb_quality.SetValue( 1 );
				nr_dev_lb_quality.SetValue( 1 );
				break;
			}
		}
	}

	int nDebugType = nr_dev_gb_debug_type.GetInt();
	m_nGBufferQuality = MAX( 0, MIN( nDebugType, 4 ) );
	int nGBQuality = nr_dev_gb_quality.GetInt();
	m_nUnknown41c = MAX( 0, MIN( nGBQuality, 2 ) );
	int nLBQuality = nr_dev_lb_quality.GetInt();
	m_nUnknown420 = MAX( 0, MIN( nLBQuality, 2 ) );

	int nSecondary;
	if ( nr_gbuffer_for_secondary_cams_enabled.GetBool() )
	{
		m_bUnknown424 = true;
		nSecondary = nQuality;
	}
	else
	{
		m_bUnknown424 = false;
		nSecondary = 0;
	}
	if ( nQuality == 2 )
		nSecondary--;
	if ( nr_gbuffer_for_secondary_cams_quality.GetInt() >= 0 )
		nSecondary = nr_gbuffer_for_secondary_cams_quality.GetInt();

	if ( nSecondary < 2 )
		nSecondary = 2;
	else if ( nSecondary > 5 )
		nSecondary = 5;

	switch ( nSecondary )
	{
	case 2:
		m_bUnknown424 = true;
		m_nSecondaryGBufferQuality = 1;
		m_nUnknown42c = 0;
		m_nUnknown430 = 0;
		break;
	case 3:
		m_bUnknown424 = true;
		m_nSecondaryGBufferQuality = 2;
		m_nUnknown42c = 0;
		m_nUnknown430 = 0;
		break;
	case 4:
		m_bUnknown424 = true;
		m_nSecondaryGBufferQuality = 3;
		m_nUnknown42c = 1;
		m_nUnknown430 = 1;
		break;
	case 5:
	case 6:
		m_bUnknown424 = true;
		m_nSecondaryGBufferQuality = m_nGBufferQuality;
		m_nUnknown42c = m_nUnknown41c;
		m_nUnknown430 = m_nUnknown420;
		break;
	default:
		m_bUnknown424 = true;
		m_nSecondaryGBufferQuality = 1;
		m_nUnknown42c = 0;
		m_nUnknown430 = 0;
		break;
	}

	m_bProceduralLights = !nr_lights_procedural_disable_all_lights.GetBool();
	m_nProceduralLightQuality = nr_lights_procedural_enable_lights_priority_check.GetBool() ? nQuality : INT_MAX;

	m_pLightEnvProxy = NULL;
	m_pDirLight = NULL;

	newLightPoint_t &point = m_PointLight47c;
	point.m_vecOrigin.Init( 0.0f, 100.0f, 0.0f );
	point.m_flRange = 1000.0f;
	point.m_vecColor.Init( 1.0f, 1.0f, 0.0f );
	point.m_flMaxDist = 5000.0f;
	point.m_nUnknown34[1] = 2;
	point.m_bHasCookie = false;
	for ( int i = 0; i < 6; i++ )
	{
		m_PointLight47c.m_bFaceEnabled[i] = true;
		m_PointLight47c.m_Faces[i].m_flParams[1] = nr_shadow_biasdepth.GetFloat();
		m_PointLight47c.m_Faces[i].m_flParams[2] = nr_shadow_biasslope.GetFloat();
		m_PointLight47c.m_Faces[i].m_flParams[4] = 1.0f;
		m_PointLight47c.m_Faces[i].m_flParams[5] = m_PointLight47c.m_flRange;
		m_PointLight47c.m_Faces[i].m_flParams[6] = 90.0f;
		m_PointLight47c.m_Faces[i].m_vecOrigin = m_PointLight47c.m_vecOrigin;
		m_PointLight47c.m_Faces[i].m_angAngles = GetCubeFaceAngles( i );
		m_PointLight47c.m_Faces[i].m_nIndex = i;
		m_PointLight47c.m_Faces[i].m_nShadowType = NEWLIGHT_SHADOW_DYNAMIC;
		m_PointLight47c.m_Faces[i].m_nShadowRes = NEWLIGHT_SHADOWRES_HIGH;
		m_PointLight47c.m_Faces[i].m_flShadowRadius = m_flDefaultShadowRadius[2];
	}

	newLightSpot_t &spot = m_SpotLightbf8;
	spot.m_vecOrigin.Init( 0.0f, 100.0f, 0.0f );
	spot.m_flRange = 1000.0f;
	spot.m_vecColor.Init( 1.0f, 1.0f, 0.0f );
	spot.m_flMaxDist = 5000.0f;
	spot.m_vecDirection.Init( 1.0f, 1.0f, -1.0f );
	spot.m_flOuterAngle = DEG2RAD( 60.0f );
	spot.m_flInnerAngle = DEG2RAD( 30.0f );
	spot.m_flUnknown4c = 2.0f;
	spot.m_nUnknown60 = 2;
	spot.m_bHasCookie = false;
	spot.m_Face.m_flParams[1] = nr_shadow_biasdepth.GetFloat();
	spot.m_Face.m_flParams[2] = nr_shadow_biasslope.GetFloat();
	spot.m_Face.m_flParams[4] = 1.0f;
	spot.m_Face.m_flParams[5] = spot.m_flRange;
	spot.m_Face.m_nShadowType = NEWLIGHT_SHADOW_DYNAMIC;
	spot.m_Face.m_nShadowRes = NEWLIGHT_SHADOWRES_HIGH;
	spot.m_Face.m_nIndex = 6;
	spot.m_Face.m_flParams[6] = RAD2DEG( spot.m_flOuterAngle );
	spot.m_Face.m_vecOrigin = spot.m_vecOrigin;
	spot.m_Face.m_angAngles = vec3_angle;
	spot.m_Face.m_flShadowRadius = m_flDefaultShadowRadius[2];

	UpdateDebugLights();

	m_ShadowSlotRects[0][0].Init( 0.0f, 0.0f, 0.0f, 0.0f );
	m_ShadowSlotRects[1][0].Init( 0.0f, 0.0f, 0.0f, 0.0f );
	m_ShadowSlotRects[2][0].Init( 0.0f, 0.0f, 0.0f, 0.0f );
	m_nShadowAtlasWidth = 0;
	m_nShadowAtlasHeight = 0;
	memset( m_vecShadowTexelOffset, 0, sizeof( m_vecShadowTexelOffset ) );
	m_flShadowSlotSize[0] = 0.0f;
	m_flShadowSlotSize[1] = 0.0f;
	m_flShadowSlotSize[2] = 0.0f;
	m_flShadowSlotUV[0] = 0.0f;
	m_flShadowSlotUV[1] = 0.0f;
	m_flShadowSlotUV[2] = 0.0f;
	m_pLightMesh0 = NULL;
	m_pLightMesh1 = NULL;
	for ( int i = 0; i < 4; i++ )
	{
		m_pPointLightMaterials[i] = NULL;
		m_pSpotLightMaterials[i] = NULL;
	}
	m_pFlashlightMaterial = NULL;
	m_pLightMesh2 = NULL;
	m_pDepthCopyMaterial = NULL;
	m_flDefaultShadowRadius[0] = 0.0f;
	m_flDefaultShadowRadius[1] = 0.0f;
	m_flDefaultShadowRadius[2] = 0.0f;

	for ( int i = 0; i < NEWRENDERER_MAX_CODE_LIGHTS; i++ )
	{
		newCodeLight_Point_t *pLight = &m_CodePointLights[i];
		pLight->Reset();
	}
	for ( int i = 0; i < NEWRENDERER_MAX_CODE_LIGHTS; i++ )
	{
		newCodeLight_Spot_t *pLight = &m_CodeSpotLights[i];
		pLight->Reset();
	}

	m_bUnknownd8b64 = false;
	m_bUnknownd8b65 = false;
	switch ( nr_shadow_quality.GetInt() )
	{
	case 2:
		m_bUnknownd8b64 = true;
		m_bUnknownd8b65 = false;
		break;
	case 3:
		m_bUnknownd8b64 = true;
		m_bUnknownd8b65 = false;
		break;
	case 4:
		m_bUnknownd8b64 = true;
		m_bUnknownd8b65 = true;
		break;
	default:
		m_bUnknownd8b64 = false;
		m_bUnknownd8b65 = false;
		break;
	}
}

CNewRenderer::CNewRenderer() : CAutoGameSystem( NULL ),
	m_bUnknown424( false ), m_bUnknown425( false ), m_bUnknown426( false ), m_bUnknown427( false ),
	m_FlashlightAxesUpdate( 0.0625f ), m_flFlashlightSpeedPrev( 0 ), m_flFlashlightSpeedTarget( 0 ), m_FlashlightSpeedUpdate( 0.25f )
{
	m_pLightPresets = NULL;
	m_bUnknown409 = false;
	m_bUnknown408 = false;
	m_bUnknown40a = false;
	m_bLightMeshesReady = false;
	m_bUnknown40c = false;
	m_bShadowRenderTargetsReady = false;
	m_bShadowsEnabled = false;
	m_bUnknown416 = false;
	m_nGBufferQuality = 0;
	m_nUnknown41c = 0;
	m_nUnknown420 = 0;
	m_bProceduralLights = false;
	m_nProceduralLightQuality = INT_MAX;
	m_bUnknown424 = false;
	m_nSecondaryGBufferQuality = 0;
	m_nUnknown42c = 0;
	m_nUnknown430 = 0;
	memset( &m_GBufferState, 0, sizeof( m_GBufferState ) );
	for ( int i = 0; i < 3; i++ )
	{
		m_ShadowSlotRects[i][0].Init( 0.0f, 0.0f, 0.0f, 0.0f );
	}
	m_pLightMesh0 = NULL;
	m_pLightMesh1 = NULL;
	for ( int i = 0; i < 4; i++ )
	{
		m_pPointLightMaterials[i] = NULL;
		m_pSpotLightMaterials[i] = NULL;
	}
	m_pLightMesh2 = NULL;
	m_pDepthCopyMaterial = NULL;
	m_bUnknownd8bc4 = true;
	m_bUnknownd8b64 = false;
	m_bUnknownd8b65 = false;
}

static char s_szGBLightPoint[5][32] = { "__GBLightPoint0", "__GBLightPoint1", "__GBLightPoint2", "__GBLightPoint3", "__GBLightPoint4" };
static char s_szGBLightPointInside[5][32] = { "__GBLightPointInside0", "__GBLightPointInside1", "__GBLightPointInside2", "__GBLightPointInside3", "__GBLightPointInside4" };
static char s_szGBLightSpot[5][32] = { "__GBLightSpot0", "__GBLightSpot1", "__GBLightSpot2", "__GBLightSpot3", "__GBLightSpot4" };
static char s_szGBLightSpotInside[5][32] = { "__GBLightSpotInside0", "__GBLightSpotInside1", "__GBLightSpotInside2", "__GBLightSpotInside3", "__GBLightSpotInside4" };

static const char *FormatSupportString( ImageFormat fmt, ImageFormat expected )
{
	return ( fmt == expected ) ? "OK" : ImageLoader::ImageFormatInfo( fmt ).m_pName;
}

void CNewRenderer::PrintInfo()
{
	Warning( "\n\n ************ Checking HardWare Support For Texture Formats ************* \n" );
	IMaterialSystem *pMaterialSystem = materials;
	ImageFormat fmtCSMLow = pMaterialSystem->GetCSMDepthTextureFormat_Low();
	ImageFormat fmtCSMHigh = pMaterialSystem->GetCSMDepthTextureFormat_High();
	ImageFormat fmtShadowLow = pMaterialSystem->GetDefShadow_DepthTextureFormat_Low();
	ImageFormat fmtShadowHigh = pMaterialSystem->GetDefShadow_DepthTextureFormat_High();
	ImageFormat fmtRT16 = pMaterialSystem->GetGbuffer_DepthRT_16();
	ImageFormat fmtRT32 = pMaterialSystem->GetGbuffer_DepthRT_32();
	ImageFormat fmtN32 = pMaterialSystem->GetGbuffer_Normal_32();
	ImageFormat fmtN64 = pMaterialSystem->GetGbuffer_Normal_64();
	ImageFormat fmtWRGB = pMaterialSystem->GetGbuffer_Warp_RGB();
	ImageFormat fmtWARGB = pMaterialSystem->GetGbuffer_Warp_ARGB();
	ImageFormat fmtD8 = pMaterialSystem->GetGbuffer_Diff_RGB8();
	ImageFormat fmtD10 = pMaterialSystem->GetGbuffer_Diff_RGB10();
	ImageFormat fmtD16 = pMaterialSystem->GetGbuffer_Diff_RGB16();
	Warning( "Depth Low: %s \n", FormatSupportString( fmtCSMLow, IMAGE_FORMAT_D16_SHADOW ) );
	Warning( "Depth High: %s \n", FormatSupportString( fmtCSMHigh, IMAGE_FORMAT_D32_SHADOW ) );
	Warning( "Depth Low: %s \n", FormatSupportString( fmtShadowLow, IMAGE_FORMAT_D16_SHADOW ) );
	Warning( "Depth High: %s \n", FormatSupportString( fmtShadowHigh, IMAGE_FORMAT_D32_SHADOW ) );
	Warning( "DepthRT 16: %s \n", FormatSupportString( fmtRT16, IMAGE_FORMAT_R16F ) );
	Warning( "DepthRT 32: %s \n", FormatSupportString( fmtRT32, IMAGE_FORMAT_R32F ) );
	Warning( "Normal 32: %s \n", FormatSupportString( fmtN32, IMAGE_FORMAT_G16R16F ) );
	Warning( "Normal 64: %s \n", FormatSupportString( fmtN64, IMAGE_FORMAT_RGBA16161616F ) );
	Warning( "warpRGB : %s \n", FormatSupportString( fmtWRGB, IMAGE_FORMAT_RGB888 ) );
	Warning( "warpRGBA : %s \n", FormatSupportString( fmtWARGB, IMAGE_FORMAT_RGBA8888 ) );
	Warning( "DiffRGB8 : %s \n", FormatSupportString( fmtD8, IMAGE_FORMAT_RGB888 ) );
	Warning( "DiffRGB10 : %s \n", FormatSupportString( fmtD10, IMAGE_FORMAT_A2R10G10B10 ) );
	Warning( "DiffRGB16 : %s \n", FormatSupportString( fmtD16, IMAGE_FORMAT_RGBA16161616F ) );
	Warning( "\n ************ ************ FORMATS ALLOCATED ************* ************* \n\n" );

	if ( !m_bUnknown409 )
	{
		Warning( "Render Targets NOT INITIALIZED" );
	}
	else
	{
		Warning( "Depth: %s \n", ImageLoader::ImageFormatInfo( m_GBufDepth->GetImageFormat() ).m_pName );
		Warning( "Depth RT: %s \n", ImageLoader::ImageFormatInfo( m_GBufDepthRT->GetImageFormat() ).m_pName );
		Warning( "Normal RT: %s \n", ImageLoader::ImageFormatInfo( m_GBufNormal->GetImageFormat() ).m_pName );
		Warning( "Warp RT: %s \n", m_GBufWarp.IsValid() ? ImageLoader::ImageFormatInfo( m_GBufWarp->GetImageFormat() ).m_pName : "NULL" );
		Warning( "Diff RT: %s \n", ImageLoader::ImageFormatInfo( m_GBufLightDiff->GetImageFormat() ).m_pName );
		Warning( "Spec RT: %s \n", m_GBufLightSpec.IsValid() ? ImageLoader::ImageFormatInfo( m_GBufLightSpec->GetImageFormat() ).m_pName : "NULL" );
		Warning( "Rim RT: %s \n", m_GBufLightSpec.IsValid() ? ImageLoader::ImageFormatInfo( m_GBufLightRim->GetImageFormat() ).m_pName : "NULL" );
		Warning( "ShadowMap: %s \n", m_ShadowMap.IsValid() ? ImageLoader::ImageFormatInfo( m_ShadowMap->GetImageFormat() ).m_pName : "NULL" );
	}

	Warning( "\n\n ************ ************ Quality Settings ************* ************* \n\n" );
	Warning( "Light Active: %d - %d \n", m_bUnknown40c != 0, nr_lights_active.GetInt() );
	Warning( "Light Quality Settings: %d - %d %d %d \n", nr_lights_quality.GetInt(), m_nGBufferQuality, m_nUnknown41c, m_nUnknown420 );
	Warning( "Light Quality Settings Secondary: %d - %d %d %d \n", nr_gbuffer_for_secondary_cams_quality.GetInt(), m_nSecondaryGBufferQuality, m_nUnknown42c, m_nUnknown430 );
	Warning( "Shadows Active: %d - %d \n", m_bShadowsEnabled != 0, nr_shadow_active.GetInt() );
	Warning( "Shadows Quality Settings: %d %d %d \n", nr_shadow_quality.GetInt(), nr_shadow_res.GetInt(), nr_shadow_filter_quality.GetInt() );
	Warning( "\n ************ *************************************** ************* \n" );
}

void CNewRenderer::InitCustomRenderTargets( IMaterialSystem *pMaterialSystem )
{
	DevMsg( "NewRenderer: InitCustomRenderTargets Called" );
	if ( !m_bUnknown416 )
		return;
	if ( !m_bUnknown40c )
		return;

	for ( int i = 0; i < 4; i++ )
	{
		if ( i > 0 && !m_bShadowsEnabled )
			break;

		KeyValues *pKeyValues = new KeyValues( "GBLight" );
		pKeyValues->SetInt( "$LightType", 0 );
		pKeyValues->SetInt( "$ShadowType", ( i == 1 || i == 3 ) );
		pKeyValues->SetInt( "$TexLight", ( i == 2 || i == 3 ) );
		pKeyValues->SetString( "$WarpAtlas", "models/effects/lightwarp_atlas" );
		pKeyValues->SetString( "$NOISE", "dev/poisonnoise" );
		pKeyValues->SetString( "$INSIDE_TYPE", "0" );
		m_pPointLightMaterials[i] = g_pMaterialSystem->FindProceduralMaterial( s_szGBLightPoint[i], TEXTURE_GROUP_OTHER, pKeyValues );
		m_pPointLightMaterials[i]->IncrementReferenceCount();

		pKeyValues = new KeyValues( "GBLight" );
		pKeyValues->SetInt( "$LightType", 0 );
		pKeyValues->SetInt( "$ShadowType", ( i == 1 || i == 3 ) );
		pKeyValues->SetInt( "$TexLight", ( i == 2 || i == 3 ) );
		pKeyValues->SetString( "$WarpAtlas", "models/effects/lightwarp_atlas" );
		pKeyValues->SetString( "$NOISE", "dev/poisonnoise" );
		pKeyValues->SetString( "$INSIDE_TYPE", "1" );
		m_pPointLightInsideMaterials[i] = g_pMaterialSystem->FindProceduralMaterial( s_szGBLightPointInside[i], TEXTURE_GROUP_OTHER, pKeyValues );
		m_pPointLightInsideMaterials[i]->IncrementReferenceCount();

		pKeyValues = new KeyValues( "GBLight" );
		pKeyValues->SetInt( "$LightType", 1 );
		pKeyValues->SetInt( "$ShadowType", ( i == 1 || i == 3 ) );
		pKeyValues->SetInt( "$TexLight", ( i == 2 || i == 3 ) );
		pKeyValues->SetString( "$WarpAtlas", "models/effects/lightwarp_atlas" );
		pKeyValues->SetString( "$NOISE", "dev/poisonnoise" );
		pKeyValues->SetString( "$INSIDE_TYPE", "0" );
		m_pSpotLightMaterials[i] = g_pMaterialSystem->FindProceduralMaterial( s_szGBLightSpot[i], TEXTURE_GROUP_OTHER, pKeyValues );
		m_pSpotLightMaterials[i]->IncrementReferenceCount();

		pKeyValues = new KeyValues( "GBLight" );
		pKeyValues->SetInt( "$LightType", 1 );
		pKeyValues->SetInt( "$ShadowType", ( i == 1 || i == 3 ) );
		pKeyValues->SetInt( "$TexLight", ( i == 2 || i == 3 ) );
		pKeyValues->SetString( "$WarpAtlas", "models/effects/lightwarp_atlas" );
		pKeyValues->SetString( "$NOISE", "dev/poisonnoise" );
		pKeyValues->SetString( "$INSIDE_TYPE", "1" );
		m_pSpotLightInsideMaterials[i] = g_pMaterialSystem->FindProceduralMaterial( s_szGBLightSpotInside[i], TEXTURE_GROUP_OTHER, pKeyValues );
		m_pSpotLightInsideMaterials[i]->IncrementReferenceCount();
	}

	KeyValues *pKeyValues = new KeyValues( "GBLight" );
	pKeyValues->SetInt( "$LightType", 0 );
	pKeyValues->SetInt( "$ShadowType", 0 );
	pKeyValues->SetInt( "$TexLight", 0 );
	pKeyValues->SetString( "$WarpAtlas", "models/effects/lightwarp_atlas" );
	pKeyValues->SetString( "$NOISE", "dev/poisonnoise" );
	pKeyValues->SetString( "$INSIDE_TYPE", "2" );
	m_pDebugModeMaterial = g_pMaterialSystem->FindProceduralMaterial( "__GBLightDebugModeMat", TEXTURE_GROUP_OTHER, pKeyValues );
	m_pDebugModeMaterial->IncrementReferenceCount();

	pKeyValues = new KeyValues( "GBLight" );
	pKeyValues->SetInt( "$LightType", 2 );
	bool bFlashlightShadows = false;
	if ( gb_flashlight_shadow_enabled.GetBool() )
		bFlashlightShadows = m_bShadowsEnabled;
	pKeyValues->SetInt( "$ShadowType", bFlashlightShadows );
	pKeyValues->SetInt( "$TexLight", m_bShadowsEnabled );
	pKeyValues->SetString( "$WarpAtlas", "models/effects/lightwarp_atlas" );
	pKeyValues->SetString( "$NOISE", "dev/poisonnoise" );
	pKeyValues->SetString( "$INSIDE_TYPE", "1" );
	if ( m_bShadowsEnabled )
		m_pFlashlightMaterial = g_pMaterialSystem->FindProceduralMaterial( "__GBLightSpot_FlashLight_Shadowed", TEXTURE_GROUP_OTHER, pKeyValues );
	else
		m_pFlashlightMaterial = g_pMaterialSystem->FindProceduralMaterial( "__GBLightSpot_FlashLight", TEXTURE_GROUP_OTHER, pKeyValues );
	m_pFlashlightMaterial->IncrementReferenceCount();

	pKeyValues = new KeyValues( "depthCopy" );
	m_pDepthCopyMaterial = g_pMaterialSystem->FindProceduralMaterial( "__depthCopy0", TEXTURE_GROUP_OTHER, pKeyValues );
	m_pDepthCopyMaterial->IncrementReferenceCount();

	ImageFormat fmtDepth16 = pMaterialSystem->GetGbuffer_DepthRT_16();
	ImageFormat fmtDepth32 = pMaterialSystem->GetGbuffer_DepthRT_32();
	ImageFormat fmtNormal32 = pMaterialSystem->GetGbuffer_Normal_32();
	ImageFormat fmtNormal64 = pMaterialSystem->GetGbuffer_Normal_64();
	ImageFormat fmtWarpRGB = pMaterialSystem->GetGbuffer_Warp_RGB();
	ImageFormat fmtWarpARGB = pMaterialSystem->GetGbuffer_Warp_ARGB();
	ImageFormat fmtDiff8 = pMaterialSystem->GetGbuffer_Diff_RGB8();
	ImageFormat fmtDiff10 = pMaterialSystem->GetGbuffer_Diff_RGB10();
	ImageFormat fmtDiff16 = pMaterialSystem->GetGbuffer_Diff_RGB16();

	int nQuality = clamp( nr_lights_quality.GetInt(), 2, 5 );

	ImageFormat fmtDepth, fmtNormal, fmtWarp, fmtDiff, fmtSpec, fmtRim;
	switch ( m_nGBufferQuality )
	{
	case 0:
		fmtDepth = fmtDepth16;
		fmtNormal = IMAGE_FORMAT_UNKNOWN;
		fmtWarp = IMAGE_FORMAT_UNKNOWN;
		fmtDiff = fmtDiff8;
		fmtSpec = IMAGE_FORMAT_UNKNOWN;
		fmtRim = IMAGE_FORMAT_UNKNOWN;
		break;
	case 1:
	case 2:
		fmtDepth = fmtDepth16;
		fmtNormal = fmtNormal32;
		fmtWarp = IMAGE_FORMAT_UNKNOWN;
		fmtDiff = fmtDiff10;
		fmtSpec = IMAGE_FORMAT_UNKNOWN;
		fmtRim = IMAGE_FORMAT_UNKNOWN;
		break;
	case 3:
		fmtDepth = fmtDepth16;
		fmtNormal = fmtNormal32;
		fmtWarp = IMAGE_FORMAT_UNKNOWN;
		fmtDiff = fmtDiff10;
		fmtSpec = IMAGE_FORMAT_UNKNOWN;
		fmtRim = IMAGE_FORMAT_UNKNOWN;
		break;
	case 4:
		switch ( nQuality )
		{
		case 3:
			fmtDepth = fmtDepth16;
			fmtNormal = fmtWarpARGB;
			fmtWarp = fmtWarpRGB;
			fmtDiff = fmtDiff16;
			fmtSpec = fmtNormal32;
			fmtRim = fmtDiff10;
			break;
		case 4:
			fmtDepth = fmtDepth16;
			fmtNormal = fmtNormal64;
			fmtWarp = fmtWarpRGB;
			fmtDiff = fmtDiff16;
			fmtSpec = fmtNormal32;
			fmtRim = fmtDiff10;
			break;
		case 5:
			fmtDepth = fmtDepth32;
			fmtNormal = fmtNormal64;
			fmtWarp = fmtWarpRGB;
			fmtDiff = fmtDiff16;
			fmtSpec = fmtNormal32;
			fmtRim = fmtDiff16;
			break;
		default:
			fmtDepth = IMAGE_FORMAT_UNKNOWN;
			fmtNormal = IMAGE_FORMAT_UNKNOWN;
			fmtWarp = IMAGE_FORMAT_UNKNOWN;
			fmtDiff = IMAGE_FORMAT_UNKNOWN;
			fmtSpec = IMAGE_FORMAT_UNKNOWN;
			fmtRim = IMAGE_FORMAT_UNKNOWN;
			break;
		}
		break;
	default:
		fmtDepth = IMAGE_FORMAT_UNKNOWN;
		fmtNormal = IMAGE_FORMAT_UNKNOWN;
		fmtWarp = IMAGE_FORMAT_UNKNOWN;
		fmtDiff = IMAGE_FORMAT_UNKNOWN;
		fmtSpec = IMAGE_FORMAT_UNKNOWN;
		fmtRim = IMAGE_FORMAT_UNKNOWN;
		break;
	}

	ImageFormat fmtDepth2, fmtNormal2, fmtWarp2, fmtDiff2, fmtSpec2, fmtRim2;
	switch ( m_nSecondaryGBufferQuality )
	{
	case 0:
		fmtDepth2 = fmtDepth16;
		fmtNormal2 = IMAGE_FORMAT_UNKNOWN;
		fmtWarp2 = IMAGE_FORMAT_UNKNOWN;
		fmtDiff2 = fmtDiff8;
		fmtSpec2 = IMAGE_FORMAT_UNKNOWN;
		fmtRim2 = IMAGE_FORMAT_UNKNOWN;
		break;
	case 1:
	case 2:
		fmtDepth2 = fmtDepth16;
		fmtNormal2 = fmtNormal32;
		fmtWarp2 = IMAGE_FORMAT_UNKNOWN;
		fmtDiff2 = fmtDiff10;
		fmtSpec2 = IMAGE_FORMAT_UNKNOWN;
		fmtRim2 = IMAGE_FORMAT_UNKNOWN;
		break;
	case 3:
		fmtDepth2 = fmtDepth16;
		fmtNormal2 = fmtNormal32;
		fmtWarp2 = IMAGE_FORMAT_UNKNOWN;
		fmtDiff2 = fmtDiff10;
		fmtSpec2 = IMAGE_FORMAT_UNKNOWN;
		fmtRim2 = IMAGE_FORMAT_UNKNOWN;
		break;
	case 4:
		fmtDepth2 = fmtDepth;
		fmtNormal2 = fmtNormal;
		fmtWarp2 = fmtWarp;
		fmtDiff2 = fmtDiff;
		fmtSpec2 = fmtSpec;
		fmtRim2 = fmtRim;
		break;
	default:
		fmtDepth2 = IMAGE_FORMAT_UNKNOWN;
		fmtNormal2 = IMAGE_FORMAT_UNKNOWN;
		fmtWarp2 = IMAGE_FORMAT_UNKNOWN;
		fmtDiff2 = IMAGE_FORMAT_UNKNOWN;
		fmtSpec2 = IMAGE_FORMAT_UNKNOWN;
		fmtRim2 = IMAGE_FORMAT_UNKNOWN;
		break;
	}

	bool bFailed = false;
	if ( fmtDepth == IMAGE_FORMAT_UNKNOWN )
	{
		bFailed = true;
	}
	else
	{
		m_GBufDepth.Init( pMaterialSystem->CreateNamedRenderTargetTextureEx2( "_rt_gbDepth", 1, 1, RT_SIZE_FULL_FRAME_BUFFER, IMAGE_FORMAT_D24S8, MATERIAL_RT_DEPTH_NONE,
			TEXTUREFLAGS_POINTSAMPLE | TEXTUREFLAGS_CLAMPS | TEXTUREFLAGS_CLAMPT, CREATERENDERTARGETFLAGS_NOEDRAM ) );
		if ( !m_GBufDepth.IsValid() )
		{
			Msg( "Cant Initiate gDepthBuffer" );
			bFailed = true;
		}
		m_GBufDepthRT.Init( pMaterialSystem->CreateNamedRenderTargetTextureEx2( "_rt_gbDepthRT", 1, 1, RT_SIZE_FULL_FRAME_BUFFER, fmtDepth, MATERIAL_RT_DEPTH_NONE,
			TEXTUREFLAGS_POINTSAMPLE | TEXTUREFLAGS_CLAMPS | TEXTUREFLAGS_CLAMPT | TEXTUREFLAGS_NOMIP, CREATERENDERTARGETFLAGS_NOEDRAM ) );
		if ( !m_GBufDepthRT.IsValid() )
		{
			Msg( "Cant Initiate gDepthBufferRT" );
			bFailed = true;
		}
		if ( fmtDepth2 != IMAGE_FORMAT_UNKNOWN )
		{
			m_GBufDepth2.Init( pMaterialSystem->CreateNamedRenderTargetTextureEx2( "_rt_gbDepth2", 1024, 1024, RT_SIZE_PICMIP, IMAGE_FORMAT_D24S8, MATERIAL_RT_DEPTH_NONE,
				TEXTUREFLAGS_POINTSAMPLE | TEXTUREFLAGS_CLAMPS | TEXTUREFLAGS_CLAMPT, CREATERENDERTARGETFLAGS_NOEDRAM ) );
			if ( !m_GBufDepth2.IsValid() )
			{
				Msg( "Cant Initiate gDepthBuffer2" );
				bFailed = true;
			}
			m_GBufDepthRT2.Init( pMaterialSystem->CreateNamedRenderTargetTextureEx2( "_rt_gbDepthRT2", 1024, 1024, RT_SIZE_PICMIP, fmtDepth2, MATERIAL_RT_DEPTH_NONE,
				TEXTUREFLAGS_POINTSAMPLE | TEXTUREFLAGS_CLAMPS | TEXTUREFLAGS_CLAMPT | TEXTUREFLAGS_NOMIP, CREATERENDERTARGETFLAGS_NOEDRAM ) );
			if ( !m_GBufDepthRT2.IsValid() )
			{
				Msg( "Cant Initiate gDepthBufferRT2" );
				bFailed = true;
			}
		}
	}

	if ( fmtNormal == IMAGE_FORMAT_UNKNOWN )
	{
		bFailed = true;
	}
	else
	{
		m_GBufNormal.Init( pMaterialSystem->CreateNamedRenderTargetTextureEx2( "_rt_gbNormal", 1, 1, RT_SIZE_FULL_FRAME_BUFFER, fmtNormal, MATERIAL_RT_DEPTH_NONE,
			TEXTUREFLAGS_POINTSAMPLE | TEXTUREFLAGS_CLAMPS | TEXTUREFLAGS_CLAMPT | TEXTUREFLAGS_NOMIP, CREATERENDERTARGETFLAGS_NOEDRAM ) );
		if ( !m_GBufNormal.IsValid() )
		{
			Msg( "Cant Initiate gNormalBuffer" );
			bFailed = true;
		}
		if ( fmtNormal2 != IMAGE_FORMAT_UNKNOWN )
		{
			m_GBufNormal2.Init( pMaterialSystem->CreateNamedRenderTargetTextureEx2( "_rt_gbNormal2", 1024, 1024, RT_SIZE_PICMIP, fmtNormal2, MATERIAL_RT_DEPTH_NONE,
				TEXTUREFLAGS_POINTSAMPLE | TEXTUREFLAGS_CLAMPS | TEXTUREFLAGS_CLAMPT | TEXTUREFLAGS_NOMIP, CREATERENDERTARGETFLAGS_NOEDRAM ) );
			if ( !m_GBufNormal2.IsValid() )
			{
				Msg( "Cant Initiate gNormalBuffer2" );
				bFailed = true;
			}
		}
	}

	if ( fmtWarp != IMAGE_FORMAT_UNKNOWN )
	{
		m_GBufWarp.Init( pMaterialSystem->CreateNamedRenderTargetTextureEx2( "_rt_gbWarp", 1, 1, RT_SIZE_FULL_FRAME_BUFFER, fmtWarp, MATERIAL_RT_DEPTH_NONE,
			TEXTUREFLAGS_POINTSAMPLE | TEXTUREFLAGS_CLAMPS | TEXTUREFLAGS_CLAMPT | TEXTUREFLAGS_NOMIP, CREATERENDERTARGETFLAGS_NOEDRAM ) );
		if ( !m_GBufWarp.IsValid() )
		{
			Msg( "Cant Initiate gWarp" );
			bFailed = true;
		}
		if ( fmtWarp2 != IMAGE_FORMAT_UNKNOWN )
		{
			m_GBufWarp2.Init( pMaterialSystem->CreateNamedRenderTargetTextureEx2( "_rt_gbWarp2", 1024, 1024, RT_SIZE_PICMIP, fmtWarp2, MATERIAL_RT_DEPTH_NONE,
				TEXTUREFLAGS_POINTSAMPLE | TEXTUREFLAGS_CLAMPS | TEXTUREFLAGS_CLAMPT | TEXTUREFLAGS_NOMIP, CREATERENDERTARGETFLAGS_NOEDRAM ) );
			if ( !m_GBufWarp2.IsValid() )
			{
				Msg( "Cant Initiate gWarp2" );
				bFailed = true;
			}
		}
	}

	if ( fmtDiff == IMAGE_FORMAT_UNKNOWN )
	{
		bFailed = true;
	}
	else
	{
		m_GBufLightDiff.Init( pMaterialSystem->CreateNamedRenderTargetTextureEx2( "_rt_gbLightDiff", 1, 1, RT_SIZE_FULL_FRAME_BUFFER, fmtDiff, MATERIAL_RT_DEPTH_SEPARATE,
			TEXTUREFLAGS_POINTSAMPLE | TEXTUREFLAGS_CLAMPS | TEXTUREFLAGS_CLAMPT | TEXTUREFLAGS_NOMIP, CREATERENDERTARGETFLAGS_NOEDRAM ) );
		if ( !m_GBufLightDiff.IsValid() )
		{
			Msg( "Cant Initiate GBufferLightDiff" );
			bFailed = true;
		}
		if ( fmtDiff2 != IMAGE_FORMAT_UNKNOWN )
		{
			m_GBufLightDiff2.Init( pMaterialSystem->CreateNamedRenderTargetTextureEx2( "_rt_gbLightDiff2", 1024, 1024, RT_SIZE_PICMIP, fmtDiff2, MATERIAL_RT_DEPTH_SEPARATE,
				TEXTUREFLAGS_POINTSAMPLE | TEXTUREFLAGS_CLAMPS | TEXTUREFLAGS_CLAMPT | TEXTUREFLAGS_NOMIP, CREATERENDERTARGETFLAGS_NOEDRAM ) );
			if ( !m_GBufLightDiff2.IsValid() )
			{
				Msg( "Cant Initiate GBufferLightDiff2" );
				bFailed = true;
			}
		}
	}

	if ( fmtSpec != IMAGE_FORMAT_UNKNOWN )
	{
		m_GBufLightSpec.Init( pMaterialSystem->CreateNamedRenderTargetTextureEx2( "_rt_gbLightSpec", 1, 1, RT_SIZE_FULL_FRAME_BUFFER, fmtSpec, MATERIAL_RT_DEPTH_NONE,
			TEXTUREFLAGS_POINTSAMPLE | TEXTUREFLAGS_CLAMPS | TEXTUREFLAGS_CLAMPT | TEXTUREFLAGS_NOMIP, CREATERENDERTARGETFLAGS_NOEDRAM ) );
		if ( !m_GBufLightSpec.IsValid() )
		{
			Msg( "Cant Initiate GBufferLightSpec" );
			bFailed = true;
		}
		if ( fmtSpec2 != IMAGE_FORMAT_UNKNOWN )
		{
			m_GBufLightSpec2.Init( pMaterialSystem->CreateNamedRenderTargetTextureEx2( "_rt_gbLightSpec2", 1024, 1024, RT_SIZE_PICMIP, fmtSpec2, MATERIAL_RT_DEPTH_NONE,
				TEXTUREFLAGS_POINTSAMPLE | TEXTUREFLAGS_CLAMPS | TEXTUREFLAGS_CLAMPT | TEXTUREFLAGS_NOMIP, CREATERENDERTARGETFLAGS_NOEDRAM ) );
			if ( !m_GBufLightSpec2.IsValid() )
			{
				Msg( "Cant Initiate GBufferLightSpec2" );
				bFailed = true;
			}
		}
	}

	if ( fmtRim != IMAGE_FORMAT_UNKNOWN )
	{
		m_GBufLightRim.Init( pMaterialSystem->CreateNamedRenderTargetTextureEx2( "_rt_gbLightRim", 1, 1, RT_SIZE_FULL_FRAME_BUFFER, fmtRim, MATERIAL_RT_DEPTH_NONE,
			TEXTUREFLAGS_POINTSAMPLE | TEXTUREFLAGS_CLAMPS | TEXTUREFLAGS_CLAMPT | TEXTUREFLAGS_NOMIP, CREATERENDERTARGETFLAGS_NOEDRAM ) );
		if ( !m_GBufLightRim.IsValid() )
		{
			Msg( "Cant Initiate GBufferLightRim" );
			bFailed = true;
		}
		if ( fmtRim2 != IMAGE_FORMAT_UNKNOWN )
		{
			m_GBufLightRim2.Init( pMaterialSystem->CreateNamedRenderTargetTextureEx2( "_rt_gbLightRim2", 1024, 1024, RT_SIZE_PICMIP, fmtRim2, MATERIAL_RT_DEPTH_NONE,
				TEXTUREFLAGS_POINTSAMPLE | TEXTUREFLAGS_CLAMPS | TEXTUREFLAGS_CLAMPT | TEXTUREFLAGS_NOMIP, CREATERENDERTARGETFLAGS_NOEDRAM ) );
			if ( !m_GBufLightRim2.IsValid() )
			{
				Msg( "Cant Initiate GBufferLightRim2" );
				bFailed = true;
			}
		}
	}

	if ( bFailed )
	{
		Msg( "\n\n Cant Initiate NewRender System XXXXXXXXXXXXXXXXXXXXXXXXXXXX \n\n" );
		m_bUnknown40c = false;
		m_bUnknown409 = false;
		return;
	}

	m_bUnknown409 = true;

	PrintInfo();
}

void CNewRenderer::ShutdownCustomRenderTargets()
{
	DevMsg( "NewRenderer: ShutdownCustomRenderTargets Called \n" );
	if ( !m_bUnknown416 )
	{
		DevMsg( "NewRenderer: ShutdownCustomRenderTargets Called OUTSIDE of SCENE ??? \n" );
		return;
	}

	for ( int i = 0; i < 4; i++ )
	{
		if ( m_pPointLightMaterials[i] )
		{
			m_pPointLightMaterials[i]->DecrementReferenceCount();
			m_pPointLightMaterials[i] = NULL;
		}
		if ( m_pPointLightInsideMaterials[i] )
		{
			m_pPointLightInsideMaterials[i]->DecrementReferenceCount();
			m_pPointLightInsideMaterials[i] = NULL;
		}
		if ( m_pSpotLightMaterials[i] )
		{
			m_pSpotLightMaterials[i]->DecrementReferenceCount();
			m_pSpotLightMaterials[i] = NULL;
		}
		if ( m_pSpotLightInsideMaterials[i] )
		{
			m_pSpotLightInsideMaterials[i]->DecrementReferenceCount();
			m_pSpotLightInsideMaterials[i] = NULL;
		}
	}

	if ( m_pDebugModeMaterial )
	{
		m_pDebugModeMaterial->DecrementReferenceCount();
		m_pDebugModeMaterial = NULL;
	}
	if ( m_pFlashlightMaterial )
	{
		m_pFlashlightMaterial->DecrementReferenceCount();
		m_pFlashlightMaterial = NULL;
	}
	if ( m_pDepthCopyMaterial )
	{
		m_pDepthCopyMaterial->DecrementReferenceCount();
		m_pDepthCopyMaterial = NULL;
	}

#ifdef OSX
	// The next map can draw skybox particles before binding its own scene depth.
	CMatRenderContextPtr pRenderContext( materials );
	pRenderContext->Flush();
	pRenderContext->SetGBufferTexDepth( NULL );
#endif
#line 1222
	m_GBufDepth.Shutdown( false );
	m_GBufDepthRT.Shutdown( false );
	m_GBufNormal.Shutdown( false );
	m_GBufWarp.Shutdown( false );
	m_GBufLightDiff.Shutdown( false );
	m_GBufUnknown448.Shutdown( false );
	m_GBufLightSpec.Shutdown( false );
	m_GBufLightRim.Shutdown( false );
	m_bUnknown409 = false;
}

bool CNewRenderer::SetupDeferredLighting()
{
	if ( m_bLightMeshesReady )
		return true;

	if ( !m_pLightPresets )
	{
		m_pLightPresets = new KeyValues( "DynamicLight" );
		if ( !m_pLightPresets->LoadFromFile( filesystem, "cfg/dynlightscript.txt", "MOD", true ) )
		{
			m_pLightPresets->deleteThis();
			m_pLightPresets = NULL;
		}
	}

	CMatRenderContextPtr pRenderContext( materials );
	CMeshBuilder meshBuilder;

	m_pLightMesh0 = pRenderContext->CreateStaticMesh( VERTEX_POSITION | VERTEX_TEXCOORD_SIZE( 0, 2 ), TEXTURE_GROUP_RENDER_TARGET );
	meshBuilder.Begin( m_pLightMesh0, MATERIAL_QUADS, 6 );
	meshBuilder.SetCompressionType( VERTEX_COMPRESSION_NONE );

	meshBuilder.Position3f( -1.0f, -1.0f, 1.0f );
	meshBuilder.TexCoord2f( 0, 0.0f, 1.0f );
	meshBuilder.AdvanceVertex();
	meshBuilder.Position3f( -1.0f, 1.0f, 1.0f );
	meshBuilder.TexCoord2f( 0, 0.0f, 0.0f );
	meshBuilder.AdvanceVertex();
	meshBuilder.Position3f( 1.0f, 1.0f, 1.0f );
	meshBuilder.TexCoord2f( 0, 1.0f, 0.0f );
	meshBuilder.AdvanceVertex();
	meshBuilder.Position3f( 1.0f, -1.0f, 1.0f );
	meshBuilder.TexCoord2f( 0, 1.0f, 1.0f );
	meshBuilder.AdvanceVertex();

	meshBuilder.Position3f( -1.0f, -1.0f, -1.0f );
	meshBuilder.TexCoord2f( 0, 0.0f, 1.0f );
	meshBuilder.AdvanceVertex();
	meshBuilder.Position3f( 1.0f, -1.0f, -1.0f );
	meshBuilder.TexCoord2f( 0, 1.0f, 1.0f );
	meshBuilder.AdvanceVertex();
	meshBuilder.Position3f( 1.0f, 1.0f, -1.0f );
	meshBuilder.TexCoord2f( 0, 1.0f, 0.0f );
	meshBuilder.AdvanceVertex();
	meshBuilder.Position3f( -1.0f, 1.0f, -1.0f );
	meshBuilder.TexCoord2f( 0, 0.0f, 0.0f );
	meshBuilder.AdvanceVertex();

	meshBuilder.Position3f( -1.0f, 1.0f, 1.0f );
	meshBuilder.TexCoord2f( 0, 0.0f, 1.0f );
	meshBuilder.AdvanceVertex();
	meshBuilder.Position3f( -1.0f, 1.0f, -1.0f );
	meshBuilder.TexCoord2f( 0, 0.0f, 0.0f );
	meshBuilder.AdvanceVertex();
	meshBuilder.Position3f( 1.0f, 1.0f, -1.0f );
	meshBuilder.TexCoord2f( 0, 1.0f, 0.0f );
	meshBuilder.AdvanceVertex();
	meshBuilder.Position3f( 1.0f, 1.0f, 1.0f );
	meshBuilder.TexCoord2f( 0, 1.0f, 1.0f );
	meshBuilder.AdvanceVertex();

	meshBuilder.Position3f( -1.0f, -1.0f, -1.0f );
	meshBuilder.TexCoord2f( 0, 0.0f, 1.0f );
	meshBuilder.AdvanceVertex();
	meshBuilder.Position3f( -1.0f, -1.0f, 1.0f );
	meshBuilder.TexCoord2f( 0, 0.0f, 0.0f );
	meshBuilder.AdvanceVertex();
	meshBuilder.Position3f( 1.0f, -1.0f, 1.0f );
	meshBuilder.TexCoord2f( 0, 1.0f, 0.0f );
	meshBuilder.AdvanceVertex();
	meshBuilder.Position3f( 1.0f, -1.0f, -1.0f );
	meshBuilder.TexCoord2f( 0, 1.0f, 1.0f );
	meshBuilder.AdvanceVertex();

	meshBuilder.Position3f( 1.0f, -1.0f, 1.0f );
	meshBuilder.TexCoord2f( 0, 0.0f, 1.0f );
	meshBuilder.AdvanceVertex();
	meshBuilder.Position3f( 1.0f, 1.0f, 1.0f );
	meshBuilder.TexCoord2f( 0, 0.0f, 0.0f );
	meshBuilder.AdvanceVertex();
	meshBuilder.Position3f( 1.0f, 1.0f, -1.0f );
	meshBuilder.TexCoord2f( 0, 1.0f, 0.0f );
	meshBuilder.AdvanceVertex();
	meshBuilder.Position3f( 1.0f, -1.0f, -1.0f );
	meshBuilder.TexCoord2f( 0, 1.0f, 1.0f );
	meshBuilder.AdvanceVertex();

	meshBuilder.Position3f( -1.0f, -1.0f, -1.0f );
	meshBuilder.TexCoord2f( 0, 0.0f, 1.0f );
	meshBuilder.AdvanceVertex();
	meshBuilder.Position3f( -1.0f, 1.0f, -1.0f );
	meshBuilder.TexCoord2f( 0, 0.0f, 0.0f );
	meshBuilder.AdvanceVertex();
	meshBuilder.Position3f( -1.0f, 1.0f, 1.0f );
	meshBuilder.TexCoord2f( 0, 1.0f, 0.0f );
	meshBuilder.AdvanceVertex();
	meshBuilder.Position3f( -1.0f, -1.0f, 1.0f );
	meshBuilder.TexCoord2f( 0, 1.0f, 1.0f );
	meshBuilder.AdvanceVertex();

	meshBuilder.End();

	m_pLightMesh1 = pRenderContext->CreateStaticMesh( VERTEX_POSITION | VERTEX_TEXCOORD_SIZE( 0, 2 ), TEXTURE_GROUP_RENDER_TARGET );
	meshBuilder.Begin( m_pLightMesh1, MATERIAL_QUADS, 6 );
	meshBuilder.SetCompressionType( VERTEX_COMPRESSION_NONE );

	meshBuilder.Position3f( -1.0f, -1.0f, 1.0f );
	meshBuilder.TexCoord2f( 0, 0.0f, 1.0f );
	meshBuilder.AdvanceVertex();
	meshBuilder.Position3f( -1.0f, 1.0f, 1.0f );
	meshBuilder.TexCoord2f( 0, 0.0f, 0.0f );
	meshBuilder.AdvanceVertex();
	meshBuilder.Position3f( 1.0f, 1.0f, 1.0f );
	meshBuilder.TexCoord2f( 0, 1.0f, 0.0f );
	meshBuilder.AdvanceVertex();
	meshBuilder.Position3f( 1.0f, -1.0f, 1.0f );
	meshBuilder.TexCoord2f( 0, 1.0f, 1.0f );
	meshBuilder.AdvanceVertex();

	meshBuilder.Position3f( -1.0f, -1.0f, -1.0f );
	meshBuilder.TexCoord2f( 0, 0.0f, 1.0f );
	meshBuilder.AdvanceVertex();
	meshBuilder.Position3f( 1.0f, -1.0f, -1.0f );
	meshBuilder.TexCoord2f( 0, 1.0f, 1.0f );
	meshBuilder.AdvanceVertex();
	meshBuilder.Position3f( 1.0f, 1.0f, -1.0f );
	meshBuilder.TexCoord2f( 0, 1.0f, 0.0f );
	meshBuilder.AdvanceVertex();
	meshBuilder.Position3f( -1.0f, 1.0f, -1.0f );
	meshBuilder.TexCoord2f( 0, 0.0f, 0.0f );
	meshBuilder.AdvanceVertex();

	meshBuilder.Position3f( -1.0f, 1.0f, 1.0f );
	meshBuilder.TexCoord2f( 0, 0.0f, 1.0f );
	meshBuilder.AdvanceVertex();
	meshBuilder.Position3f( -1.0f, 1.0f, -1.0f );
	meshBuilder.TexCoord2f( 0, 0.0f, 0.0f );
	meshBuilder.AdvanceVertex();
	meshBuilder.Position3f( 1.0f, 1.0f, -1.0f );
	meshBuilder.TexCoord2f( 0, 1.0f, 0.0f );
	meshBuilder.AdvanceVertex();
	meshBuilder.Position3f( 1.0f, 1.0f, 1.0f );
	meshBuilder.TexCoord2f( 0, 1.0f, 1.0f );
	meshBuilder.AdvanceVertex();

	meshBuilder.Position3f( -1.0f, -1.0f, -1.0f );
	meshBuilder.TexCoord2f( 0, 0.0f, 1.0f );
	meshBuilder.AdvanceVertex();
	meshBuilder.Position3f( -1.0f, -1.0f, 1.0f );
	meshBuilder.TexCoord2f( 0, 0.0f, 0.0f );
	meshBuilder.AdvanceVertex();
	meshBuilder.Position3f( 1.0f, -1.0f, 1.0f );
	meshBuilder.TexCoord2f( 0, 1.0f, 0.0f );
	meshBuilder.AdvanceVertex();
	meshBuilder.Position3f( 1.0f, -1.0f, -1.0f );
	meshBuilder.TexCoord2f( 0, 1.0f, 1.0f );
	meshBuilder.AdvanceVertex();

	meshBuilder.Position3f( 1.0f, -1.0f, 1.0f );
	meshBuilder.TexCoord2f( 0, 0.0f, 1.0f );
	meshBuilder.AdvanceVertex();
	meshBuilder.Position3f( 1.0f, 1.0f, 1.0f );
	meshBuilder.TexCoord2f( 0, 0.0f, 0.0f );
	meshBuilder.AdvanceVertex();
	meshBuilder.Position3f( 1.0f, 1.0f, -1.0f );
	meshBuilder.TexCoord2f( 0, 1.0f, 0.0f );
	meshBuilder.AdvanceVertex();
	meshBuilder.Position3f( 1.0f, -1.0f, -1.0f );
	meshBuilder.TexCoord2f( 0, 1.0f, 1.0f );
	meshBuilder.AdvanceVertex();

	meshBuilder.Position3f( -1.0f, -1.0f, -1.0f );
	meshBuilder.TexCoord2f( 0, 0.0f, 1.0f );
	meshBuilder.AdvanceVertex();
	meshBuilder.Position3f( -1.0f, 1.0f, -1.0f );
	meshBuilder.TexCoord2f( 0, 0.0f, 0.0f );
	meshBuilder.AdvanceVertex();
	meshBuilder.Position3f( -1.0f, 1.0f, 1.0f );
	meshBuilder.TexCoord2f( 0, 1.0f, 0.0f );
	meshBuilder.AdvanceVertex();
	meshBuilder.Position3f( -1.0f, -1.0f, 1.0f );
	meshBuilder.TexCoord2f( 0, 1.0f, 1.0f );
	meshBuilder.AdvanceVertex();

	meshBuilder.End();

	m_pLightMesh2 = pRenderContext->CreateStaticMesh( VERTEX_POSITION | VERTEX_TEXCOORD_SIZE( 0, 2 ), TEXTURE_GROUP_RENDER_TARGET );
	meshBuilder.Begin( m_pLightMesh2, MATERIAL_QUADS, 1 );
	meshBuilder.SetCompressionType( VERTEX_COMPRESSION_NONE );

	meshBuilder.Position3f( -1.0f, -1.0f, 0.0f );
	meshBuilder.TexCoord2f( 0, 0.0f, 1.0f );
	meshBuilder.AdvanceVertex();
	meshBuilder.Position3f( -1.0f, 1.0f, 0.0f );
	meshBuilder.TexCoord2f( 0, 0.0f, 0.0f );
	meshBuilder.AdvanceVertex();
	meshBuilder.Position3f( 1.0f, 1.0f, 0.0f );
	meshBuilder.TexCoord2f( 0, 1.0f, 0.0f );
	meshBuilder.AdvanceVertex();
	meshBuilder.Position3f( 1.0f, -1.0f, 0.0f );
	meshBuilder.TexCoord2f( 0, 1.0f, 1.0f );
	meshBuilder.AdvanceVertex();

	meshBuilder.End();

	m_bLightMeshesReady = true;
	return true;
}

Vector4D CNewRenderer::GetShadowSlotRect( int nSlot, int nShadowRes )
{
	switch ( nShadowRes )
	{
	case NEWLIGHT_SHADOWRES_LOW:
	{
		Vector4D r = GetAtlasRect( nSlot, 8 );
		r *= 0.25f;
		r += Vector4D( 0.25f, 0.25f, 0.25f, 0.25f );
		r += Vector4D( 0.5f, 0.5f, 0.5f, 0.5f );
		return r;
	}
	case NEWLIGHT_SHADOWRES_HIGH:
	{
		return GetAtlasRect( nSlot, 8 );
	}
	case NEWLIGHT_SHADOWRES_MEDIUM:
	{
		Vector4D r = GetAtlasRect( nSlot, 8 );
		r *= 0.5f;
		r += Vector4D( 0.5f, 0.5f, 0.5f, 0.5f );
		return r;
	}
	default:
		return Vector4D( 0.0f, 0.0f, 0.0f, 0.0f );
	}
}

Vector4D CNewRenderer::GetAtlasRect( int nIndex, int nGrid )
{
	float flSize = 1.0f / nGrid;
	int x = MAX( 0, nIndex % nGrid );
	int y = nIndex / nGrid;
	return Vector4D( x * flSize, y * flSize, ( x + 1 ) * flSize, ( y + 1 ) * flSize );
}

void CNewRenderer::ShutdownLightMeshes()
{
	{
		CMatRenderContextPtr pRenderContext( materials );
		pRenderContext->DestroyStaticMesh( m_pLightMesh0 );
		pRenderContext->DestroyStaticMesh( m_pLightMesh1 );
		pRenderContext->DestroyStaticMesh( m_pLightMesh2 );
	}

	if ( m_pLightPresets )
	{
		m_pLightPresets->deleteThis();
		m_pLightPresets = NULL;
	}
	m_bLightMeshesReady = false;
}

void CNewRenderer::LevelShutdownPostEntity()
{
	DevMsg( "CNewRenderer::LevelShutdownPostEntity\n" );
	ShutdownCustomRenderTargets();
	ShutdownShadowRenderTargets();

	CMatRenderContextPtr pRenderContext( materials );
	if ( pRenderContext )
		ShutdownLightMeshes();
	ResetLightLists();
	m_bUnknown416 = false;
}

void CNewRenderer::ComputeShadowSlotRects()
{
	for ( int i = 0; i < NEWRENDERER_MAX_SHADOW_SLOTS; i++ )
		m_ShadowSlotRects[0][i] = GetShadowSlotRect( i, NEWLIGHT_SHADOWRES_HIGH );
	for ( int i = 0; i < NEWRENDERER_MAX_SHADOW_SLOTS; i++ )
		m_ShadowSlotRects[1][i] = GetShadowSlotRect( i, NEWLIGHT_SHADOWRES_MEDIUM );
	for ( int i = 0; i < NEWRENDERER_MAX_SHADOW_SLOTS; i++ )
		m_ShadowSlotRects[2][i] = GetShadowSlotRect( i, NEWLIGHT_SHADOWRES_LOW );
}

void CNewRenderer::SetupShadowAtlas()
{
	m_nNerf4Ways = 0;
	m_nGbufferOnSecondaryCams = 0;
	m_nGbufferOnRefractions = 0;
	m_nGbufferOnReflections = 0;
	m_bUnknown01c[0] = false;
	m_bUnknown01c[1] = false;
	m_bUnknown01c[2] = false;
	m_bUnknown01c[3] = false;

	if ( m_bShadowsEnabled )
	{
		float flScale = powf( 0.5f, (float)nr_shadow_res.GetInt() );
		int nAtlasSize;
		float flLow, flMedium, flHigh;
		if ( nr_shadow_res_dkvk.GetBool() )
		{
			flHigh = 2048.0f;
			nAtlasSize = 16384;
			flMedium = 1024.0f;
			flLow = 512.0f;
		}
		else
		{
			flLow = flScale * 256.0f;
			nAtlasSize = (int)( flScale * 8192.0f );
			flMedium = flScale * 512.0f;
			flHigh = flScale * 1024.0f;
		}
		m_nShadowAtlasWidth = nAtlasSize;
		m_nShadowAtlasHeight = nAtlasSize;
		m_flShadowSlotUV[0] = 0.03125f;
		m_flShadowSlotUV[1] = 0.0625f;
		m_flShadowSlotUV[2] = 0.125f;
		m_flShadowSlotSize[0] = flLow;
		m_flShadowSlotSize[1] = flMedium;
		m_flShadowSlotSize[2] = flHigh;
		m_flDefaultShadowRadius[0] = nr_shadow_rad_Low.GetFloat() / m_nShadowAtlasWidth;
		m_flDefaultShadowRadius[1] = nr_shadow_rad_Med.GetFloat() / m_nShadowAtlasWidth;
		m_flDefaultShadowRadius[2] = nr_shadow_rad_High.GetFloat() / m_nShadowAtlasWidth;
		float flHalfTexelLow = 0.5f / m_flShadowSlotSize[0];
		float flHalfTexelMedium = 0.5f / m_flShadowSlotSize[1];
		float flHalfTexelHigh = 0.5f / m_flShadowSlotSize[2];
		m_vecShadowTexelOffset[0].Init( flHalfTexelLow, flHalfTexelLow, -flHalfTexelLow, -flHalfTexelLow );
		m_vecShadowTexelOffset[1].Init( flHalfTexelMedium, flHalfTexelMedium, -flHalfTexelMedium, -flHalfTexelMedium );
		m_vecShadowTexelOffset[2].Init( flHalfTexelHigh, flHalfTexelHigh, -flHalfTexelHigh, -flHalfTexelHigh );

		for ( int i = 0; i < NEWRENDERER_MAX_SHADOW_SLOTS; i++ )
			m_FreeShadowSlotsHigh.AddToTail( i );
		for ( int i = 0; i < NEWRENDERER_MAX_SHADOW_SLOTS; i++ )
			m_FreeShadowSlotsMedium.AddToTail( i );
		for ( int i = 0; i < NEWRENDERER_MAX_SHADOW_SLOTS - 1; i++ )
			m_FreeShadowSlotsLow.AddToTail( i );

		ComputeShadowSlotRects();
	}

	for ( int i = 0; i < NEWRENDERER_MAX_CODE_LIGHTS; i++ )
	{
		m_CodePointLights[i].m_nPoolIndex = i;
		m_FreeCodePointLights.AddToTail( i );
	}
	for ( int i = 0; i < NEWRENDERER_MAX_CODE_LIGHTS; i++ )
	{
		m_CodeSpotLights[i].m_nPoolIndex = i;
		m_FreeCodeSpotLights.AddToTail( i );
	}
	m_bUnknown40a = true;
}

void CNewRenderer::SortShadowUpdateQueue()
{
	if ( m_ShadowUpdateQueue.Count() > 1 )
	{
		qsort( m_ShadowUpdateQueue.Base(), m_ShadowUpdateQueue.Count(), sizeof( newLightShadowFace_t * ), ( int (*)( const void *, const void * ) )ShadowFaceUpdateCountCompare );
	}
}

void CNewRenderer::SetNerf4Ways( bool bEnable )
{
	m_nNerf4Ways = bEnable;
}

void CNewRenderer::SetDisableGbufferOnSecondaryCams( bool bEnable )
{
	m_nGbufferOnSecondaryCams = bEnable;
	if ( !m_nGbufferOnSecondaryCams )
	{
		m_nGbufferOnRefractions = 0;
		m_nGbufferOnReflections = 0;
	}
}

void CNewRenderer::SetDisableGbufferOnRefractions( bool bEnable )
{
	m_nGbufferOnRefractions = bEnable;
}

void CNewRenderer::SetDisableGbufferOnReflections( bool bEnable )
{
	m_nGbufferOnReflections = bEnable;
}

bool CNewRenderer::AllocSpotShadowSlot( newLightShadowFace_t *pFace )
{
	switch ( pFace->m_nShadowRes )
	{
	case NEWLIGHT_SHADOWRES_HIGH:
		if ( m_FreeShadowSlotsHigh.Count() > 0 )
		{
			pFace->m_nIndex = m_FreeShadowSlotsHigh[0];
			if ( pFace->m_flShadowRadius < 0.0f )
				pFace->m_flShadowRadius = m_flDefaultShadowRadius[2];
			else
				pFace->m_flShadowRadius = pFace->m_flShadowRadius / (float)m_nShadowAtlasWidth;
			m_FreeShadowSlotsHigh.Remove( 0 );
			return true;
		}
		pFace->m_nShadowType = NEWLIGHT_SHADOW_NONE;
		Warning( "ShadowMap Slot Allocation for SPOT FAILED!!!!!!!! \n ResType: LOW  FreeSlots: %d \n", m_FreeShadowSlotsHigh.Count() );
		return false;
	case NEWLIGHT_SHADOWRES_MEDIUM:
		if ( m_FreeShadowSlotsMedium.Count() > 0 )
		{
			pFace->m_nIndex = m_FreeShadowSlotsMedium[0];
			if ( pFace->m_flShadowRadius < 0.0f )
				pFace->m_flShadowRadius = m_flDefaultShadowRadius[1];
			else
				pFace->m_flShadowRadius = pFace->m_flShadowRadius / (float)m_nShadowAtlasWidth;
			m_FreeShadowSlotsMedium.Remove( 0 );
			return true;
		}
		pFace->m_nShadowType = NEWLIGHT_SHADOW_NONE;
		Warning( "ShadowMap Slot Allocation for SPOT FAILED!!!!!!!! \n ResType: LOW  FreeSlots: %d \n", m_FreeShadowSlotsMedium.Count() );
		return false;
	case NEWLIGHT_SHADOWRES_LOW:
		if ( m_FreeShadowSlotsLow.Count() > 0 )
		{
			pFace->m_nIndex = m_FreeShadowSlotsLow[0];
			if ( pFace->m_flShadowRadius < 0.0f )
				pFace->m_flShadowRadius = m_flDefaultShadowRadius[0];
			else
				pFace->m_flShadowRadius = pFace->m_flShadowRadius / (float)m_nShadowAtlasWidth;
			m_FreeShadowSlotsLow.Remove( 0 );
			return true;
		}
		pFace->m_nShadowType = NEWLIGHT_SHADOW_NONE;
		Warning( "ShadowMap Slot Allocation for SPOT FAILED!!!!!!!! \n ResType: LOW  FreeSlots: %d \n", m_FreeShadowSlotsLow.Count() );
		return false;
	default:
		pFace->m_nShadowType = NEWLIGHT_SHADOW_NONE;
		Warning( "ShadowMap Slot Allocation for SPOT FAILED!!!!!!!! UNKNOWN SHADOW MAP RES TYPE \n" );
		return false;
	}
}

bool CNewRenderer::FreeSpotShadowSlot( newLightShadowFace_t *pFace )
{
	switch ( pFace->m_nShadowRes )
	{
	case NEWLIGHT_SHADOWRES_LOW:
		{
			int nIndex = pFace->m_nIndex;
			if ( nIndex >= 0 )
			{
				m_FreeShadowSlotsLow.AddToTail( nIndex );
				pFace->m_nIndex = -1;
			}
		}
		break;
	case NEWLIGHT_SHADOWRES_HIGH:
		{
			int nIndex = pFace->m_nIndex;
			if ( nIndex >= 0 )
			{
				m_FreeShadowSlotsHigh.AddToTail( nIndex );
				pFace->m_nIndex = -1;
			}
		}
		break;
	case NEWLIGHT_SHADOWRES_MEDIUM:
		{
			int nIndex = pFace->m_nIndex;
			if ( nIndex >= 0 )
			{
				m_FreeShadowSlotsMedium.AddToTail( nIndex );
				pFace->m_nIndex = -1;
			}
		}
		break;
	default:
		return false;
	}
	return true;
}

bool CNewRenderer::ClearShadowSlot( newLightShadowFace_t *pFace )
{
	pFace->m_nIndex = -1;
	pFace->m_vecUnknown4c.Init( 1.0f, 1.0f, 1.0f, 1.0f );
	return true;
}

bool CNewRenderer::AllocPointShadowSlots( newLightPoint_t *pLight, int nSlots )
{
	switch ( pLight->m_Faces[0].m_nShadowRes )
	{
	case NEWLIGHT_SHADOWRES_HIGH:
	{
		if ( m_FreeShadowSlotsHigh.Count() >= nSlots )
		{
#ifdef _MSC_VER
			for ( int i = 0; i < 6; i++ )
			{
				if ( pLight->m_Faces[i].m_nShadowType > NEWLIGHT_SHADOW_NONE )
				{
					pLight->m_Faces[i].m_nIndex = m_FreeShadowSlotsHigh[0];
					m_FreeShadowSlotsHigh.Remove( 0 );
					pLight->m_Faces[i].m_angAngles = GetCubeFaceAngles( i );
					if ( pLight->m_Faces[i].m_flShadowRadius < 0.0f )
						pLight->m_Faces[i].m_flShadowRadius = m_flDefaultShadowRadius[2];
					else
						pLight->m_Faces[i].m_flShadowRadius = pLight->m_Faces[i].m_flShadowRadius / (float)m_nShadowAtlasWidth;
				}
				else
				{
					ClearShadowSlot( &pLight->m_Faces[i] );
				}
			}
#else
			newLightShadowFace_t *pFaces = pLight->m_Faces;
			for ( int i = 0; i < 6; i++ )
			{
				if ( pFaces[i].m_nShadowType > NEWLIGHT_SHADOW_NONE )
				{
					pFaces[i].m_nIndex = m_FreeShadowSlotsHigh[0];
					m_FreeShadowSlotsHigh.Remove( 0 );
					QAngle ang = GetCubeFaceAngles( i );
					pFaces[i].m_angAngles.x = ang.x;
					pFaces[i].m_angAngles.y = ang.y;
					pFaces[i].m_angAngles.z = ang.z;
					if ( pFaces[i].m_flShadowRadius < 0.0f )
						pFaces[i].m_flShadowRadius = m_flDefaultShadowRadius[2];
					else
						pFaces[i].m_flShadowRadius = pFaces[i].m_flShadowRadius / (float)m_nShadowAtlasWidth;
				}
				else
				{
					ClearShadowSlot( &pFaces[i] );
				}
			}
#endif
			return true;
		}
		for ( int i = 0; i < 6; i++ )
		{
			pLight->m_Faces[i].m_nShadowType = NEWLIGHT_SHADOW_NONE;
		}
		Warning( "ShadowMap Slot Allocation for PointLight FAILED!!!!!!!! \n ResType: HIGH  FreeSlots: %d Requested: %d \n", m_FreeShadowSlotsHigh.Count(), nSlots );
		return false;
	}
	case NEWLIGHT_SHADOWRES_MEDIUM:
	{
		if ( m_FreeShadowSlotsMedium.Count() >= nSlots )
		{
#ifdef _MSC_VER
			for ( int i = 0; i < 6; i++ )
			{
				if ( pLight->m_Faces[i].m_nShadowType > NEWLIGHT_SHADOW_NONE )
				{
					pLight->m_Faces[i].m_nIndex = m_FreeShadowSlotsMedium[0];
					m_FreeShadowSlotsMedium.Remove( 0 );
					pLight->m_Faces[i].m_angAngles = GetCubeFaceAngles( i );
					if ( pLight->m_Faces[i].m_flShadowRadius < 0.0f )
						pLight->m_Faces[i].m_flShadowRadius = m_flDefaultShadowRadius[1];
					else
						pLight->m_Faces[i].m_flShadowRadius = pLight->m_Faces[i].m_flShadowRadius / (float)m_nShadowAtlasWidth;
				}
				else
				{
					ClearShadowSlot( &pLight->m_Faces[i] );
				}
			}
#else
			newLightShadowFace_t *pFaces = pLight->m_Faces;
			for ( int i = 0; i < 6; i++ )
			{
				if ( pFaces[i].m_nShadowType > NEWLIGHT_SHADOW_NONE )
				{
					pFaces[i].m_nIndex = m_FreeShadowSlotsMedium[0];
					m_FreeShadowSlotsMedium.Remove( 0 );
					QAngle ang = GetCubeFaceAngles( i );
					pFaces[i].m_angAngles.x = ang.x;
					pFaces[i].m_angAngles.y = ang.y;
					pFaces[i].m_angAngles.z = ang.z;
					if ( pFaces[i].m_flShadowRadius < 0.0f )
						pFaces[i].m_flShadowRadius = m_flDefaultShadowRadius[1];
					else
						pFaces[i].m_flShadowRadius = pFaces[i].m_flShadowRadius / (float)m_nShadowAtlasWidth;
				}
				else
				{
					ClearShadowSlot( &pFaces[i] );
				}
			}
#endif
			return true;
		}
		for ( int i = 0; i < 6; i++ )
		{
			pLight->m_Faces[i].m_nShadowType = NEWLIGHT_SHADOW_NONE;
		}
		Warning( "ShadowMap Slot Allocation for PointLight FAILED!!!!!!!! \n ResType: Medium  FreeSlots: %d Requested: %d \n", m_FreeShadowSlotsMedium.Count(), nSlots );
		return false;
	}
	case NEWLIGHT_SHADOWRES_LOW:
	{
		if ( m_FreeShadowSlotsLow.Count() >= nSlots )
		{
#ifdef _MSC_VER
			for ( int i = 0; i < 6; i++ )
			{
				if ( pLight->m_Faces[i].m_nShadowType > NEWLIGHT_SHADOW_NONE )
				{
					pLight->m_Faces[i].m_nIndex = m_FreeShadowSlotsLow[0];
					m_FreeShadowSlotsLow.Remove( 0 );
					pLight->m_Faces[i].m_angAngles = GetCubeFaceAngles( i );
					if ( pLight->m_Faces[i].m_flShadowRadius < 0.0f )
						pLight->m_Faces[i].m_flShadowRadius = m_flDefaultShadowRadius[0];
					else
						pLight->m_Faces[i].m_flShadowRadius = pLight->m_Faces[i].m_flShadowRadius / (float)m_nShadowAtlasWidth;
				}
				else
				{
					ClearShadowSlot( &pLight->m_Faces[i] );
				}
			}
#else
			newLightShadowFace_t *pFaces = pLight->m_Faces;
			for ( int i = 0; i < 6; i++ )
			{
				if ( pFaces[i].m_nShadowType > NEWLIGHT_SHADOW_NONE )
				{
					pFaces[i].m_nIndex = m_FreeShadowSlotsLow[0];
					m_FreeShadowSlotsLow.Remove( 0 );
					QAngle ang = GetCubeFaceAngles( i );
					pFaces[i].m_angAngles.x = ang.x;
					pFaces[i].m_angAngles.y = ang.y;
					pFaces[i].m_angAngles.z = ang.z;
					if ( pFaces[i].m_flShadowRadius < 0.0f )
						pFaces[i].m_flShadowRadius = m_flDefaultShadowRadius[0];
					else
						pFaces[i].m_flShadowRadius = pFaces[i].m_flShadowRadius / (float)m_nShadowAtlasWidth;
				}
				else
				{
					ClearShadowSlot( &pFaces[i] );
				}
			}
#endif
			return true;
		}
		for ( int i = 0; i < 6; i++ )
		{
			pLight->m_Faces[i].m_nShadowType = NEWLIGHT_SHADOW_NONE;
		}
		Warning( "ShadowMap Slot Allocation for PointLight FAILED!!!!!!!! \n ResType: LOW  FreeSlots: %d Requested: %d \n", m_FreeShadowSlotsLow.Count(), nSlots );
		return false;
	}
	default:
		for ( int i = 0; i < 6; i++ )
		{
			pLight->m_Faces[i].m_nShadowType = NEWLIGHT_SHADOW_NONE;
		}
		Warning( "ShadowMap Slot Allocation for PointLight FAILED!!!!!!!! >>>> UNKNOWN SHADOW MAP RES \n" );
		return false;
	}
}

bool CNewRenderer::FreePointShadowSlots( newLightPoint_t *pLight )
{
	switch ( pLight->m_Faces[0].m_nShadowRes )
	{
	case NEWLIGHT_SHADOWRES_LOW:
		for ( int i = 0; i < 6; i++ )
		{
			int nIndex = pLight->m_Faces[i].m_nIndex;
			if ( nIndex >= 0 )
				m_FreeShadowSlotsLow.AddToTail( nIndex );
		}
		break;
	case NEWLIGHT_SHADOWRES_HIGH:
		for ( int i = 0; i < 6; i++ )
		{
			int nIndex = pLight->m_Faces[i].m_nIndex;
			if ( nIndex >= 0 )
				m_FreeShadowSlotsHigh.AddToTail( nIndex );
		}
		break;
	case NEWLIGHT_SHADOWRES_MEDIUM:
		for ( int i = 0; i < 6; i++ )
		{
			int nIndex = pLight->m_Faces[i].m_nIndex;
			if ( nIndex >= 0 )
				m_FreeShadowSlotsMedium.AddToTail( nIndex );
		}
		break;
	default:
		return false;
	}
	return true;
}

void CNewRenderer::SetLightEnvProxy( C_BaseEntity *pEntity )
{
	if ( m_pLightEnvProxy )
	{
		Error( "Cg_NewRenderer. More than 1 Light_env Proxy Dir light not allowed." );
		return;
	}
	m_pLightEnvProxy = pEntity;
}

void CNewRenderer::SetDirLight( C_BaseEntity *pEntity )
{
	if ( m_pDirLight )
	{
		Error( "Cg_NewRenderer. More than 1 Dir light not allowed." );
		return;
	}
	m_pDirLight = pEntity;
}

void CNewRenderer::RemoveLightEnvProxy( C_BaseEntity *pEntity )
{
	if ( m_pLightEnvProxy != pEntity )
	{
		Error( "Cg_NewRenderer. LightEnvProxy being removed is different from the one registered." );
		return;
	}
	m_pLightEnvProxy = NULL;
}

void CNewRenderer::RemoveDirLight( C_BaseEntity *pEntity )
{
	if ( m_pDirLight != pEntity )
	{
		Error( "Cg_NewRenderer. DirLight being removed is different from the one registered." );
		return;
	}
	m_pDirLight = NULL;
}

void CNewRenderer::AddPointLight( newLightPoint_t *pLight )
{
	for ( int i = 0; i < 6; i++ )
	{
		pLight->m_Faces[i].m_nIndex = -1;
	}

	if ( nr_shadow_quality.GetInt() == 0 )
	{
		for ( int i = 0; i < 6; i++ )
		{
			pLight->m_Faces[i].m_nShadowType = NEWLIGHT_SHADOW_NONE;
			pLight->m_bFaceEnabled[i] = false;
		}
		pLight->m_bHasCookie = false;
	}
	else if ( nr_shadow_quality.GetInt() <= 2 )
	{
		pLight->m_bHasCookie = nr_shadow_quality.GetInt() > 1 ? pLight->m_bHasCookie : false;
		for ( int i = 0; i < 6; i++ )
		{
			if ( pLight->m_bFaceEnabled[i] )
			{
				newLightShadowFace_t &face = pLight->m_Faces[i];
				if ( face.m_nShadowType == NEWLIGHT_SHADOW_STATIONARY )
					face.m_nShadowType = NEWLIGHT_SHADOW_STATIC;
				if ( nr_shadow_quality.GetInt() < 3 && face.m_nShadowType == NEWLIGHT_SHADOW_DYNAMIC )
					face.m_nShadowType = NEWLIGHT_SHADOW_NONE;
			}
		}
	}

	for ( int i = 0; i < 6; i++ )
	{
		pLight->m_Faces[i].m_pPointLight = pLight;
		newLightShadowFace_t &face = pLight->m_Faces[i];
		switch ( face.m_nShadowType )
		{
		case NEWLIGHT_SHADOW_STATIC:
			face.m_bState[0] = false;
			face.m_bState[1] = true;
			face.m_bState[2] = false;
			face.m_bState[3] = true;
			face.m_bState[4] = false;
			break;
		case NEWLIGHT_SHADOW_STATIONARY:
			face.m_bState[0] = true;
			face.m_bState[1] = true;
			face.m_bState[2] = false;
			face.m_bState[3] = true;
			face.m_bState[4] = false;
			break;
		case NEWLIGHT_SHADOW_DYNAMIC:
			face.m_bState[0] = false;
			face.m_bState[1] = true;
			face.m_bState[2] = false;
			face.m_bState[3] = true;
			face.m_bState[4] = true;
			break;
		default:
			face.m_bState[0] = false;
			face.m_bState[1] = false;
			face.m_bState[2] = false;
			face.m_bState[3] = false;
			face.m_bState[4] = false;
			break;
		}
	}

	int nShadowedFaces = 0;
	for ( int i = 0; i < 6; i++ )
	{
		if ( pLight->m_Faces[i].m_nShadowType != NEWLIGHT_SHADOW_NONE )
			nShadowedFaces++;
	}

	if ( nShadowedFaces > 0 )
	{
		pLight->m_bShadowSlotsAssigned = AllocPointShadowSlots( pLight, nShadowedFaces );
		if ( nr_debug_shadow_print_indices_assignment.GetBool() )
		{
			Msg( "NR::AddPoint:- ShadowAssign:%i - %d, %d, %d, %d, %d, %d \n", pLight->m_bShadowSlotsAssigned,
				pLight->m_Faces[0].m_nIndex, pLight->m_Faces[1].m_nIndex, pLight->m_Faces[2].m_nIndex,
				pLight->m_Faces[3].m_nIndex, pLight->m_Faces[4].m_nIndex, pLight->m_Faces[5].m_nIndex );
		}
	}

	m_PointLights.AddToTail( pLight );
	pLight->m_bRegistered = true;
}

void CNewRenderer::RemovePointLight( newLightPoint_t *pLight )
{
	if ( pLight->m_Faces[0].m_nShadowType != NEWLIGHT_SHADOW_NONE )
		FreePointShadowSlots( pLight );

	m_PointLights.FindAndFastRemove( pLight );
	pLight->m_bRegistered = false;

	for ( int i = 0; i < 6; i++ )
	{
		pLight->m_Faces[i].m_nIndex = -1;
	}
}

newCodeLight_Point_t *CNewRenderer::CreateCodePointLight( int nQualityLevel )
{
	if ( !m_bProceduralLights )
	{
		DevMsg( "CodeSpotLight - Procedural Lights ARE OFF \n" );
		return NULL;
	}
	auto checkQuality = [this]( int nQuality ) { return nQuality > m_nProceduralLightQuality; };
	if ( checkQuality( nQualityLevel ) )
	{
		DevMsg( 2, "CodeSpotLight - Procedural Lights Quality LEvel TOO LOW \n" );
		return NULL;
	}
	if ( m_FreeCodePointLights.Count() > 0 )
	{
		int nIndex = m_FreeCodePointLights[0];
		m_FreeCodePointLights.Remove( 0 );
		newCodeLight_Point_t *pLight = &m_CodePointLights[nIndex];
		pLight->Reset();
		return pLight;
	}

	DevMsg( "CodePointLight - No Free Slots \n" );
	return NULL;
}

void CNewRenderer::FreeCodePointLight( newCodeLight_Point_t *pLight )
{
	m_FreeCodePointLights.AddToTail( pLight->m_nPoolIndex );
}

void CNewRenderer::AddCodeLight( newCodeLight_Point_t *pLight )
{
	if ( !m_bProceduralLights || pLight->m_nQualityLevel > m_nProceduralLightQuality )
		return;

	for ( int i = 0; i < 6; i++ )
	{
		pLight->m_Faces[i].m_nIndex = -1;
	}

	if ( nr_shadow_quality.GetInt() == 0 )
	{
		for ( int i = 0; i < 6; i++ )
		{
			pLight->m_bFaceEnabled[i] = false;
			pLight->m_Faces[i].m_nShadowType = NEWLIGHT_SHADOW_NONE;
		}
		pLight->m_bHasCookie = false;
	}
	else if ( nr_shadow_quality.GetInt() <= 2 )
	{
		pLight->m_bHasCookie = nr_shadow_quality.GetInt() > 1 ? pLight->m_bHasCookie : false;
		for ( int i = 0; i < 6; i++ )
		{
			newLightShadowFace_t &face = pLight->m_Faces[i];
			if ( pLight->m_bFaceEnabled[i] )
			{
				if ( face.m_nShadowType == NEWLIGHT_SHADOW_STATIONARY )
					face.m_nShadowType = NEWLIGHT_SHADOW_STATIC;
				if ( nr_shadow_quality.GetInt() < 3 && face.m_nShadowType == NEWLIGHT_SHADOW_DYNAMIC )
					face.m_nShadowType = NEWLIGHT_SHADOW_NONE;
			}
			else
			{
				face.m_nShadowType = NEWLIGHT_SHADOW_NONE;
			}
		}
	}

	for ( int i = 0; i < 6; i++ )
	{
		newLightShadowFace_t &face = pLight->m_Faces[i];
		face.m_pPointLight = pLight;
		if ( !pLight->m_bFaceEnabled[i] )
			pLight->m_Faces[i].m_nShadowType = NEWLIGHT_SHADOW_NONE;
#ifdef _MSC_VER
		switch ( face.m_nShadowType )
		{
		case NEWLIGHT_SHADOW_STATIC:
			face.m_bState[1] = true;
			face.m_bState[0] = false;
			face.m_bState[2] = false;
			face.m_bState[3] = true;
			face.m_bState[4] = false;
			break;
		case NEWLIGHT_SHADOW_STATIONARY:
			face.m_bState[1] = true;
			face.m_bState[0] = true;
			face.m_bState[2] = false;
			face.m_bState[3] = true;
			face.m_bState[4] = false;
			break;
		case NEWLIGHT_SHADOW_DYNAMIC:
			face.m_bState[1] = true;
			face.m_bState[0] = false;
			face.m_bState[2] = false;
			face.m_bState[3] = true;
			face.m_bState[4] = true;
			break;
		default:
			face.m_bState[1] = false;
			face.m_bState[0] = false;
			face.m_bState[2] = false;
			face.m_bState[3] = false;
			face.m_bState[4] = false;
			break;
		}
#else
		if ( face.m_nShadowType == NEWLIGHT_SHADOW_STATIONARY )
		{
			face.m_bState[0] = true;
		stationary_tail:
			face.m_bState[1] = true;
			face.m_bState[2] = false;
			face.m_bState[3] = true;
			face.m_bState[4] = false;
		}
		else if ( face.m_nShadowType == NEWLIGHT_SHADOW_DYNAMIC )
		{
			face.m_bState[0] = false;
			face.m_bState[1] = true;
			face.m_bState[2] = false;
			face.m_bState[3] = true;
			face.m_bState[4] = true;
		}
		else if ( face.m_nShadowType == NEWLIGHT_SHADOW_STATIC )
		{
			face.m_bState[0] = false;
			goto stationary_tail;
		}
		else
		{
			face.m_bState[0] = false;
			face.m_bState[1] = false;
			face.m_bState[2] = false;
			face.m_bState[3] = false;
			face.m_bState[4] = false;
		}
#endif
	}

	int nShadowedFaces = 0;
	for ( int i = 0; i < 6; i++ )
	{
		if ( pLight->m_Faces[i].m_nShadowType != NEWLIGHT_SHADOW_NONE )
			nShadowedFaces++;
	}

	if ( nShadowedFaces > 0 )
	{
		pLight->m_bShadowSlotsAssigned = AllocPointShadowSlots( pLight, nShadowedFaces );
		if ( nr_debug_shadow_print_indices_assignment.GetBool() )
		{
			Msg( "NR::AddCodePoint:- ShadowAssign:%i - %d, %d, %d, %d, %d, %d \n", pLight->m_bShadowSlotsAssigned,
				pLight->m_Faces[0].m_nIndex, pLight->m_Faces[1].m_nIndex, pLight->m_Faces[2].m_nIndex,
				pLight->m_Faces[3].m_nIndex, pLight->m_Faces[4].m_nIndex, pLight->m_Faces[5].m_nIndex );
		}
	}

	m_PointLightList0.AddToTail( pLight );
	if ( pLight->m_flDieTime > 0.001f )
		m_PointLightList1.AddToTail( pLight );
	if ( pLight->m_pAttachEntity )
		m_PointLightList2.AddToTail( pLight );
	pLight->m_bRegistered = true;
}

void CNewRenderer::RemoveCodeLight( newCodeLight_Point_t *pLight )
{
	if ( !pLight )
	{
#line 2653
		DevMsg( "%s: %d - Surely, you can't be serious. The ptrLight is nullptr!\nI am serious... and don't call me Shirley.\n\n", __FUNCTION__, __LINE__ );
		return;
	}

	if ( pLight->m_Faces[0].m_nShadowType != NEWLIGHT_SHADOW_NONE )
		FreePointShadowSlots( pLight );

	m_PointLightList0.FindAndFastRemove( pLight );
	m_PointLightList1.FindAndFastRemove( pLight );
	m_PointLightList2.FindAndFastRemove( pLight );

	for ( int i = 0; i < 6; i++ )
	{
		pLight->m_Faces[i].m_nIndex = -1;
	}
	pLight->m_bRegistered = false;
}

void CNewRenderer::AddSpotLight( newLightSpot_t *pLight )
{
	pLight->m_Face.m_nIndex = -1;

	if ( nr_shadow_quality.GetInt() == 0 )
	{
#ifdef _MSC_VER
		pLight->m_bHasCookie = false;
		pLight->m_Face.m_nShadowType = NEWLIGHT_SHADOW_NONE;
#else
		pLight->m_Face.m_nShadowType = NEWLIGHT_SHADOW_NONE;
		pLight->m_bHasCookie = false;
#endif
	}
	else if ( nr_shadow_quality.GetInt() <= 2 )
	{
		pLight->m_bHasCookie = nr_shadow_quality.GetInt() > 1 ? pLight->m_bHasCookie : false;
		if ( pLight->m_Face.m_nShadowType == NEWLIGHT_SHADOW_STATIONARY )
			pLight->m_Face.m_nShadowType = NEWLIGHT_SHADOW_STATIC;
		if ( nr_shadow_quality.GetInt() < 3 && pLight->m_Face.m_nShadowType == NEWLIGHT_SHADOW_DYNAMIC )
			pLight->m_Face.m_nShadowType = NEWLIGHT_SHADOW_NONE;
	}

	pLight->m_Face.m_pSpotLight = pLight;
	newLightShadowFace_t &face = pLight->m_Face;
	switch ( face.m_nShadowType )
	{
	case NEWLIGHT_SHADOW_STATIONARY:
		face.m_bState[0] = true;
		face.m_bState[1] = true;
		face.m_bState[2] = false;
		face.m_bState[3] = true;
		face.m_bState[4] = false;
		break;
	case NEWLIGHT_SHADOW_DYNAMIC:
		face.m_bState[0] = false;
		face.m_bState[1] = true;
		face.m_bState[2] = false;
		face.m_bState[3] = true;
		face.m_bState[4] = true;
		break;
	case NEWLIGHT_SHADOW_STATIC:
		face.m_bState[0] = false;
		face.m_bState[1] = true;
		face.m_bState[2] = false;
		face.m_bState[3] = true;
		face.m_bState[4] = false;
		break;
	default:
		face.m_bState[0] = false;
		face.m_bState[1] = false;
		face.m_bState[2] = false;
		face.m_bState[3] = false;
		face.m_bState[4] = false;
		break;
	}

	if ( face.m_nShadowType != NEWLIGHT_SHADOW_NONE )
	{
		pLight->m_bShadowSlotsAssigned = AllocSpotShadowSlot( &face );
		if ( nr_debug_shadow_print_indices_assignment.GetBool() )
		{
			Msg( "NR::AddSpot:- ShadowAssign:%i - %d \n", pLight->m_bShadowSlotsAssigned, pLight->m_Face.m_nIndex );
		}
	}

	m_SpotLights.AddToTail( pLight );
	pLight->m_bRegistered = true;
}

void CNewRenderer::RemoveSpotLight( newLightSpot_t *pLight )
{
	if ( pLight->m_Face.m_nShadowType != NEWLIGHT_SHADOW_NONE )
		FreeSpotShadowSlot( &pLight->m_Face );

	m_SpotLights.FindAndFastRemove( pLight );
	pLight->m_bRegistered = false;
	pLight->m_Face.m_nIndex = -1;
}

newCodeLight_Spot_t *CNewRenderer::CreateCodeSpotLight( int nQualityLevel )
{
	if ( !m_bProceduralLights )
	{
		DevMsg( "CodeSpotLight - Procedural Lights ARE OFF \n" );
		return NULL;
	}
	auto checkQuality = [this]( int nQuality ) { return nQuality > m_nProceduralLightQuality; };
	if ( checkQuality( nQualityLevel ) )
	{
		DevMsg( 2, "CodeSpotLight - Procedural Lights Quality LEvel TOO LOW \n" );
		return NULL;
	}
	if ( m_FreeCodeSpotLights.Count() > 0 )
	{
		int nIndex = m_FreeCodeSpotLights[0];
		m_FreeCodeSpotLights.Remove( 0 );
		newCodeLight_Spot_t *pLight = &m_CodeSpotLights[nIndex];
		pLight->Reset();
		return pLight;
	}

	DevMsg( "CodeSpotLight - No Free Slots \n" );
	return NULL;
}

void CNewRenderer::FreeCodeSpotLight( newCodeLight_Spot_t *pLight )
{
	m_FreeCodeSpotLights.AddToTail( pLight->m_nPoolIndex );
}

void CNewRenderer::AddCodeSpotLight( newCodeLight_Spot_t *pLight )
{
	if ( !m_bProceduralLights || pLight->m_nQualityLevel > m_nProceduralLightQuality )
		return;

	pLight->m_Face.m_nIndex = -1;

	if ( nr_shadow_quality.GetInt() == 0 )
	{
		pLight->m_Face.m_nShadowType = NEWLIGHT_SHADOW_NONE;
		pLight->m_bHasCookie = false;
	}
	else if ( nr_shadow_quality.GetInt() <= 2 )
	{
		pLight->m_bHasCookie = nr_shadow_quality.GetInt() > 1 ? pLight->m_bHasCookie : false;
		if ( pLight->m_Face.m_nShadowType == NEWLIGHT_SHADOW_STATIONARY )
			pLight->m_Face.m_nShadowType = NEWLIGHT_SHADOW_STATIC;
		if ( nr_shadow_quality.GetInt() < 3 && pLight->m_Face.m_nShadowType == NEWLIGHT_SHADOW_DYNAMIC )
			pLight->m_Face.m_nShadowType = NEWLIGHT_SHADOW_NONE;
	}

	pLight->m_Face.m_pSpotLight = pLight;
	newLightShadowFace_t &face = pLight->m_Face;
	switch ( face.m_nShadowType )
	{
	case NEWLIGHT_SHADOW_STATIONARY:
		face.m_bState[0] = true;
		face.m_bState[1] = true;
		face.m_bState[2] = false;
		face.m_bState[3] = true;
		face.m_bState[4] = false;
		break;
	case NEWLIGHT_SHADOW_DYNAMIC:
		face.m_bState[0] = false;
		face.m_bState[1] = true;
		face.m_bState[2] = false;
		face.m_bState[3] = true;
		face.m_bState[4] = true;
		break;
	case NEWLIGHT_SHADOW_STATIC:
		face.m_bState[0] = false;
		face.m_bState[1] = true;
		face.m_bState[2] = false;
		face.m_bState[3] = true;
		face.m_bState[4] = false;
		break;
	default:
		face.m_bState[0] = false;
		face.m_bState[1] = false;
		face.m_bState[2] = false;
		face.m_bState[3] = false;
		face.m_bState[4] = false;
		break;
	}

	if ( face.m_nShadowType != NEWLIGHT_SHADOW_NONE )
	{
		pLight->m_bShadowSlotsAssigned = AllocSpotShadowSlot( &face );
		if ( nr_debug_shadow_print_indices_assignment.GetBool() )
		{
			Msg( "NR::AddCodeSpot:- ShadowAssign:%i - %d \n", pLight->m_bShadowSlotsAssigned, pLight->m_Face.m_nIndex );
		}
	}

	m_SpotLightList0.AddToTail( pLight );
	if ( pLight->m_flDieTime > 0.001f )
		m_SpotLightList1.AddToTail( pLight );
	if ( pLight->m_pAttachEntity )
		m_SpotLightList2.AddToTail( pLight );
	pLight->m_bRegistered = true;
}

void CNewRenderer::RemoveCodeSpotLight( newCodeLight_Spot_t *pLight )
{
	if ( pLight->m_Face.m_nShadowType != NEWLIGHT_SHADOW_NONE )
		FreeSpotShadowSlot( &pLight->m_Face );

	m_SpotLightList0.FindAndFastRemove( pLight );
	m_SpotLightList1.FindAndFastRemove( pLight );
	m_SpotLightList2.FindAndFastRemove( pLight );
	pLight->m_bRegistered = false;
	pLight->m_Face.m_nIndex = -1;
}

bool CNewRenderer::InitShadowRenderTargets( IMaterialSystem *pMaterialSystem )
{
	if ( !m_bUnknown40c )
		return false;
	if ( !m_bUnknown409 )
		return false;

	if ( !m_bShadowsEnabled )
	{
		m_bShadowRenderTargetsReady = false;
		return false;
	}

	ImageFormat shadowFormat = pMaterialSystem->GetDefShadow_DepthTextureFormat_Low();
	ImageFormat staticFormat = pMaterialSystem->GetGbuffer_DepthRT_32();
	if ( shadowFormat == IMAGE_FORMAT_UNKNOWN || staticFormat == IMAGE_FORMAT_UNKNOWN )
		return false;

	m_ShadowMap.Init( pMaterialSystem->CreateNamedRenderTargetTextureEx2( "_rt_gbShadowMap", m_nShadowAtlasWidth, m_nShadowAtlasHeight,
		RT_SIZE_LITERAL, shadowFormat, MATERIAL_RT_DEPTH_NONE,
		TEXTUREFLAGS_TRILINEAR | TEXTUREFLAGS_CLAMPS | TEXTUREFLAGS_CLAMPT | TEXTUREFLAGS_NOMIP, CREATERENDERTARGETFLAGS_NOEDRAM ) );
	if ( !m_ShadowMap.IsValid() )
	{
		Msg( "Cant Initiate _rt_gbShadowMap" );
		return false;
	}

	ImageFormat nullFormat = g_pMaterialSystemHardwareConfig->GetNullTextureFormat();
	m_ShadowMapRT.Init( pMaterialSystem->CreateNamedRenderTargetTextureEx2( "_rt_gbShadowMapRT", m_nShadowAtlasWidth, m_nShadowAtlasHeight,
		RT_SIZE_LITERAL, nullFormat, MATERIAL_RT_DEPTH_NONE,
		TEXTUREFLAGS_POINTSAMPLE | TEXTUREFLAGS_CLAMPS | TEXTUREFLAGS_CLAMPT | TEXTUREFLAGS_NOMIP, CREATERENDERTARGETFLAGS_NOEDRAM ) );
	if ( !m_ShadowMapRT.IsValid() )
	{
		Msg( "Cant Initiate _rt_gbShadowMapRT" );
		return false;
	}

	m_ShadowMapStaticRT.Init( pMaterialSystem->CreateNamedRenderTargetTextureEx2( "_rt_gbShadowMapStaticRT", m_nShadowAtlasWidth, m_nShadowAtlasHeight,
		RT_SIZE_LITERAL, staticFormat, MATERIAL_RT_DEPTH_NONE,
		TEXTUREFLAGS_POINTSAMPLE | TEXTUREFLAGS_CLAMPS | TEXTUREFLAGS_CLAMPT | TEXTUREFLAGS_NOMIP, CREATERENDERTARGETFLAGS_NOEDRAM ) );
	if ( !m_ShadowMapStaticRT.IsValid() )
	{
		Msg( "Cant Initiate _rt_gbShadowMapStaticRT" );
		return false;
	}

	m_ShadowMapFlashlight.Init( pMaterialSystem->CreateNamedRenderTargetTextureEx2( "_rt_gbShadowMapFlashLight", 1024, 1024,
		RT_SIZE_LITERAL, shadowFormat, MATERIAL_RT_DEPTH_NONE,
		TEXTUREFLAGS_TRILINEAR | TEXTUREFLAGS_CLAMPS | TEXTUREFLAGS_CLAMPT | TEXTUREFLAGS_NOMIP, CREATERENDERTARGETFLAGS_NOEDRAM ) );
	if ( !m_ShadowMapFlashlight.IsValid() )
	{
		Msg( "Cant Initiate _rt_gbShadowMapFlashLight" );
		return false;
	}

	m_ShadowMapFlashlightRT.Init( pMaterialSystem->CreateNamedRenderTargetTextureEx2( "_rt_gbShadowMapFlashLightRT", 1024, 1024,
		RT_SIZE_LITERAL, nullFormat, MATERIAL_RT_DEPTH_NONE,
		TEXTUREFLAGS_POINTSAMPLE | TEXTUREFLAGS_CLAMPS | TEXTUREFLAGS_CLAMPT | TEXTUREFLAGS_NOMIP, CREATERENDERTARGETFLAGS_NOEDRAM ) );
	if ( !m_ShadowMapFlashlightRT.IsValid() )
	{
		Msg( "Cant Initiate _rt_gbShadowMapFlashLightRT" );
		return false;
	}

	m_FlashlightTexture.Init( "effects/flashlight001", TEXTURE_GROUP_OTHER, true );
	m_bShadowRenderTargetsReady = true;
	return true;
}

void CNewRenderer::ShutdownShadowRenderTargets()
{
	m_bShadowRenderTargetsReady = false;
	m_ShadowMapRT.Shutdown( false );
	m_ShadowMap.Shutdown( false );
	m_ShadowMapStaticRT.Shutdown( false );
	m_ShadowMapFlashlight.Shutdown( false );
}

void CNewRenderer::ClearGBufferTargets()
{
	CMatRenderContextPtr pRenderContext( materials );
	pRenderContext->PushRenderTargetAndViewport( m_GBufLightDiff );
	pRenderContext->ClearColor4ub( 0, 0, 0, 0 );
	pRenderContext->SetRenderTargetEx( 1, m_GBufLightSpec );
	pRenderContext->SetRenderTargetEx( 2, m_GBufLightRim );
	pRenderContext->CullMode( MATERIAL_CULLMODE_NONE );
	pRenderContext->ClearBuffers( true, true, true );
	pRenderContext->SetRenderTargetEx( 1, NULL );
	pRenderContext->SetRenderTargetEx( 2, NULL );
	pRenderContext->PopRenderTargetAndViewport();
}

void CNewRenderer::ClearSecondaryGBufferTargets()
{
	CMatRenderContextPtr pRenderContext( materials );
	pRenderContext->PushRenderTargetAndViewport( m_GBufLightDiff2 );
	pRenderContext->ClearColor4ub( 0, 0, 0, 0 );
	pRenderContext->SetRenderTargetEx( 1, m_GBufLightSpec2 );
	pRenderContext->SetRenderTargetEx( 2, m_GBufLightRim2 );
	pRenderContext->CullMode( MATERIAL_CULLMODE_NONE );
	pRenderContext->ClearBuffers( true, true, true );
	pRenderContext->SetRenderTargetEx( 1, NULL );
	pRenderContext->SetRenderTargetEx( 2, NULL );
	pRenderContext->PopRenderTargetAndViewport();
}

static inline bool IsPointLightInside( Vector vecOrigin, float flRadius, Vector vecEye, float flZNear, float flThreshold )
{
	return !nr_debug_lights_mesh.GetBool() && ( ( flRadius + flZNear ) * ( flRadius + flZNear ) * 4.0f + flThreshold > ( vecOrigin - vecEye ).LengthSqr() || nr_debug_lights_mesh_fullscreen.GetBool() );
}

void CNewRenderer::UpdatePerCamera( CBase3dView *pView, const CViewSetup &view, bool bMainView, int nViewID )
{
	VPROF_BUDGET( "CNewRenderer::UpdatePerCamera", "DEFERRED_LIGHTS" );

	if ( !m_bUnknown40c )
		return;

	static ConVarRef nr_fps_spam( "nr_fps_spam" );
	static NRPerfStats_t s_Stats( "DefLights UpdatePerCamera" );
	static NRPerfStats_t s_StatsSecondary( "DefLights UpdatePerCamera SecondaryCam" );
	if ( bMainView )
		s_Stats.Start();
	else
		s_StatsSecondary.Start();

	VMatrix matView, matProj, matViewProj;
	view.ComputeViewMatrices( &matView, &matProj, &matViewProj );
	MatrixInverseGeneral( matViewProj, m_GBufferState.m_matProjectionToWorld );
	m_GBufferState.m_matWorldToProjection = matViewProj;
	m_GBufferState.m_vecCameraOrigin = view.origin;
	m_GBufferState.m_flInvViewWidth = 1.0f / view.width;
	m_GBufferState.m_flInvViewHeight = 1.0f / view.height;
	m_GBufferState.m_nShadowFilterQuality = nr_shadow_filter_quality.GetInt();
	m_GBufferState.m_flInvShadowAtlasSize = 1.0f / m_nShadowAtlasWidth;

	float flZNear = view.zNear;
	float flThreshold = nr_lights_vol_check_threshold.GetFloat();
	float flBloat = flThreshold + flZNear;

	for ( int i = 0; i < 4; i++ )
	{
		m_VisiblePointLights0[i].RemoveAll();
		m_VisiblePointLights1[i].RemoveAll();
	}

	Frustum_t frustum = FrustumCache()->m_Frustums[0];
	Vector vecEye = view.origin;

	for ( int i = 0; i < m_PointLights.Count(); i++ )
	{
		if ( !m_PointLights[i]->m_bActive )
			continue;
		if ( nr_debug_cull_deferred_lights.GetBool() && !m_PointLights[i]->m_bDrawnThisFrame )
			continue;

		if ( IsPointLightInside( m_PointLights[i]->m_vecOrigin, m_PointLights[i]->m_flRange, vecEye, flZNear, flThreshold ) )
			m_VisiblePointLights1[m_PointLights[i]->m_bShadowSlotsAssigned + m_PointLights[i]->m_bHasCookie * 2].AddToTail( m_PointLights[i] );
		else
			m_VisiblePointLights0[m_PointLights[i]->m_bShadowSlotsAssigned + m_PointLights[i]->m_bHasCookie * 2].AddToTail( m_PointLights[i] );
	}

	for ( int i = 0; i < m_PointLightList0.Count(); i++ )
	{
		if ( m_PointLightList0[i]->m_bActive )
		{
			if ( nr_debug_cull_deferred_lights.GetBool() )
			{
				static ConVarRef nr_debug_cull_deferred_code_lights_via_bsp( "nr_debug_cull_deferred_code_lights_via_bsp" );
				const Vector &vecMins = m_PointLightList0[i]->m_vecUnknown498;
				const Vector &vecMaxs = m_PointLightList0[i]->m_vecUnknown4a4;
				if ( R_CullBox( vecMins, vecMaxs, frustum ) || ( nr_debug_cull_deferred_code_lights_via_bsp.GetBool() && engine->IsOccluded( vecMins, vecMaxs ) ) )
					continue;
			}

			for ( int j = 0; j < 6; j++ )
			{
				newCodeLight_Point_t *pLight = m_PointLightList0[i];
				pLight->m_bDrawnThisFrame = true;
				newLightShadowFace_t *pFaces = pLight->m_Faces;
				for ( int k = 0; k < 6; k++ )
				{
					newLightShadowFace_t &face = pFaces[k];
					if ( face.m_nShadowType > NEWLIGHT_SHADOW_NONE )
					{
						if ( face.m_nShadowType == NEWLIGHT_SHADOW_STATIC && face.m_bRendered )
							continue;
						face.m_nUpdateCount++;
						face.m_bNeedsUpdate = true;
					}
				}
			}

			if ( IsPointLightInside( m_PointLightList0[i]->m_vecOrigin, m_PointLightList0[i]->m_flRange, vecEye, flZNear, flThreshold ) )
				m_VisiblePointLights1[m_PointLightList0[i]->m_bShadowSlotsAssigned + m_PointLightList0[i]->m_bHasCookie * 2].AddToTail( m_PointLightList0[i] );
			else
				m_VisiblePointLights0[m_PointLightList0[i]->m_bShadowSlotsAssigned + m_PointLightList0[i]->m_bHasCookie * 2].AddToTail( m_PointLightList0[i] );
		}
	}

	for ( int i = 0; i < 4; i++ )
	{
		m_VisibleSpotLights0[i].RemoveAll();
		m_VisibleSpotLights1[i].RemoveAll();
	}

	for ( int i = 0; i < m_SpotLights.Count(); i++ )
	{
		if ( !m_SpotLights[i]->m_bActive )
			continue;
		if ( nr_debug_cull_deferred_lights.GetBool() && !m_SpotLights[i]->m_bDrawnThisFrame )
			continue;

		Vector vecMins = m_SpotLights[i]->m_vecUnknown188 - Vector( flBloat, flBloat, flBloat );
		Vector vecMaxs = m_SpotLights[i]->m_vecUnknown194 + Vector( flBloat, flBloat, flBloat );
		if ( !nr_debug_lights_mesh.GetBool() && ( IsPointInBounds( vecEye, vecMins, vecMaxs ) || nr_debug_lights_mesh_fullscreen.GetBool() ) )
			m_VisibleSpotLights1[m_SpotLights[i]->m_bShadowSlotsAssigned + m_SpotLights[i]->m_bHasCookie * 2].AddToTail( m_SpotLights[i] );
		else
			m_VisibleSpotLights0[m_SpotLights[i]->m_bShadowSlotsAssigned + m_SpotLights[i]->m_bHasCookie * 2].AddToTail( m_SpotLights[i] );
	}

	for ( int i = 0; i < m_SpotLightList0.Count(); i++ )
	{
		if ( m_SpotLightList0[i]->m_bActive )
		{
			if ( nr_debug_cull_deferred_lights.GetBool() )
			{
				static ConVarRef nr_debug_cull_deferred_code_lights_via_bsp( "nr_debug_cull_deferred_code_lights_via_bsp" );
				const Vector &vecMins = m_SpotLightList0[i]->m_vecUnknown188;
				const Vector &vecMaxs = m_SpotLightList0[i]->m_vecUnknown194;
				if ( R_CullBox( vecMins, vecMaxs, frustum ) || ( nr_debug_cull_deferred_code_lights_via_bsp.GetBool() && engine->IsOccluded( vecMins, vecMaxs ) ) )
					continue;
			}

			m_SpotLightList0[i]->m_bDrawnThisFrame = true;
			newLightShadowFace_t &face = m_SpotLightList0[i]->m_Face;
			if ( face.m_nShadowType > NEWLIGHT_SHADOW_NONE && ( face.m_nShadowType != NEWLIGHT_SHADOW_STATIC || !face.m_bRendered ) )
			{
				face.m_nUpdateCount++;
				face.m_bNeedsUpdate = true;
			}

			Vector vecMins = m_SpotLightList0[i]->m_vecUnknown188 - Vector( flBloat, flBloat, flBloat );
			Vector vecMaxs = m_SpotLightList0[i]->m_vecUnknown194 + Vector( flBloat, flBloat, flBloat );
			if ( !nr_debug_lights_mesh.GetBool() && ( IsPointInBounds( vecEye, vecMins, vecMaxs ) || nr_debug_lights_mesh_fullscreen.GetBool() ) )
				m_VisibleSpotLights1[m_SpotLightList0[i]->m_bShadowSlotsAssigned + m_SpotLightList0[i]->m_bHasCookie * 2].AddToTail( m_SpotLightList0[i] );
			else
				m_VisibleSpotLights0[m_SpotLightList0[i]->m_bShadowSlotsAssigned + m_SpotLightList0[i]->m_bHasCookie * 2].AddToTail( m_SpotLightList0[i] );
		}
	}

	if ( bMainView )
	{
		s_Stats.End();
		if ( nr_fps_spam.GetInt() > 0 )
			DevMsg( " %s - ms : %g  Avg: %g \n", s_Stats.m_szName, s_Stats.m_flLast, s_Stats.m_flAvg );
	}
	else
	{
		s_StatsSecondary.End();
		if ( nr_fps_spam.GetInt() > 0 )
			DevMsg( " %s - ms : %g  Avg: %g \n", s_StatsSecondary.m_szName, s_StatsSecondary.m_flLast, s_StatsSecondary.m_flAvg );
	}
}

void CNewRenderer::UpdatePointLights( const CViewSetup &view )
{
	static ConVarRef nr_debug_force_lightstyle( "nr_debug_force_lightstyle" );
	static Vector s_vecUnit( 1.0f, 1.0f, 1.0f );
	static newCodeLight_Point_t *s_pExpiredLights[NEWRENDERER_MAX_CODE_LIGHTS];

	bool bShadows = m_bShadowRenderTargetsReady && nr_shadow_quality.GetInt() > 0;
	if ( gb_point_debug_enabled.GetBool() )
	{
		bool bShadow = bShadows && gb_point_shadow_debug_enabled.GetBool();
		newLightPoint_t &light = m_PointLight47c;
		Vector vec;

		UTIL_StringToFloatArray( vec.Base(), 3, gb_point_Pos.GetString() );
		light.m_vecOrigin = vec;
		light.m_flRange = gb_point_Range.GetFloat();
		UTIL_StringToFloatArray( vec.Base(), 3, gb_point_ColAmbient.GetString() );
		light.m_vecUnknown18 = vec;
		UTIL_StringToFloatArray( vec.Base(), 3, gb_point_Col.GetString() );
		light.m_vecColor = vec;
		light.m_flMaxDist = gb_point_Intensity.GetFloat();
		if ( nr_debug_force_lightstyle.GetInt() > 0 )
		{
			light.m_flMaxDist *= GetDebugLightStyleValue( nr_debug_force_lightstyle.GetInt() );
		}
		*(float *)&light.m_nUnknown34[0] = gb_point_SpecMul.GetFloat();

		for ( int i = 0; i < 6; i++ )
		{
			newLightShadowFace_t &face = light.m_Faces[i];
			light.m_bFaceEnabled[i] = bShadow;
			face.m_flParams[1] = gb_point_shadow_biasdepth.GetFloat();
			face.m_flParams[2] = gb_point_shadow_bias_slope.GetFloat();
			face.m_flParams[4] = gb_point_shadow_nearZ.GetFloat();
			face.m_flParams[5] = light.m_flRange;
			face.m_nShadowRes = clamp( gb_point_shadow_lod.GetInt(), 0, 2 );
			face.m_nIndex = i;
			face.m_flShadowRadius = m_flDefaultShadowRadius[face.m_nShadowRes];
			face.m_vecOrigin = light.m_vecOrigin;
		}

		newLightShaderData_t &data = light.m_ShaderData;
		data.m_vecCenter = light.m_vecOrigin;
		data.m_vecExtents = s_vecUnit * ( light.m_flRange * 1.4142135f );
		data.m_vecOrigin = light.m_vecOrigin;
		data.m_flRange = light.m_flRange;
		data.m_vecColor = light.m_vecColor * light.m_flMaxDist;
		data.m_flSpecMul = *(float *)&light.m_nUnknown34[0];
		data.m_vecAmbient = light.m_vecUnknown18;
		data.m_vecUnknown60.Init();
		data.m_flNormalBias = nr_shadow_biasnormaloffset.GetFloat();
		for ( int i = 0; i < 6; i++ )
		{
			data.m_matShadow[i] = light.m_Faces[i].m_matShadow;
			data.m_vecShadowRect[i] = light.m_Faces[i].m_vecUnknown4c;
			if ( nr_shadow_rad_override.GetInt() > 0 )
				data.m_flShadowRadius[i] = nr_shadow_rad_radius.GetFloat() / m_nShadowAtlasWidth;
			else
				data.m_flShadowRadius[i] = light.m_Faces[i].m_flShadowRadius;
		}
	}

	int nExpired = 0;
	for ( int i = 0; i < m_PointLightList1.Count(); i++ )
	{
		if ( m_PointLightList1[i]->m_flDieTime < gpGlobals->curtime )
		{
			s_pExpiredLights[nExpired++] = m_PointLightList1[i];
		}
	}
	for ( int i = 0; i < nExpired; i++ )
	{
		RemoveCodeLight( s_pExpiredLights[i] );
		FreeCodePointLight( s_pExpiredLights[i] );
	}

	for ( int i = 0; i < m_PointLightList2.Count(); i++ )
	{
		newCodeLight_Point_t *pLight = m_PointLightList2[i];
		pLight->m_vecOrigin = pLight->m_pAttachEntity->GetAbsOrigin() + *reinterpret_cast< Vector * >( pLight->m_nUnknown7a0 );
		for ( int j = 0; j < 6; j++ )
		{
			pLight->m_Faces[j].m_vecOrigin = pLight->m_vecOrigin;
		}
	}

	for ( int i = 0; i < 4; i++ )
	{
		m_VisiblePointLights0[i].RemoveAll();
	}

	for ( int i = 0; i < m_PointLights.Count(); i++ )
	{
		if ( !m_PointLights[i]->m_bActive )
			continue;

		m_PointLights[i]->m_ShaderData.m_vecCenter = m_PointLights[i]->m_vecOrigin;
		m_PointLights[i]->m_ShaderData.m_vecExtents = s_vecUnit * ( m_PointLights[i]->m_flRange * 1.4142135f );
		m_PointLights[i]->m_ShaderData.m_vecOrigin = m_PointLights[i]->m_vecOrigin;
		m_PointLights[i]->m_ShaderData.m_flRange = m_PointLights[i]->m_flRange;
		m_PointLights[i]->m_ShaderData.m_vecColor = m_PointLights[i]->m_vecColor * m_PointLights[i]->m_flMaxDist;
		m_PointLights[i]->m_ShaderData.m_flSpecMul = *(float *)&m_PointLights[i]->m_nUnknown34[0];
		m_PointLights[i]->m_ShaderData.m_vecAmbient = m_PointLights[i]->m_vecUnknown18;
		m_PointLights[i]->m_ShaderData.m_vecUnknown60.Init();
		m_PointLights[i]->m_ShaderData.m_flNormalBias = nr_shadow_biasoverwrite_generic.GetBool() ? nr_shadow_biasnormaloffset.GetFloat() : m_PointLights[i]->m_Faces[0].m_flParams[3];
		m_PointLights[i]->m_ShaderData.m_matCookie = m_PointLights[i]->m_matCookie;
		for ( int j = 0; j < 6; j++ )
		{
			m_PointLights[i]->m_ShaderData.m_matShadow[j] = m_PointLights[i]->m_Faces[j].m_matShadow;
			m_PointLights[i]->m_ShaderData.m_vecShadowRect[j] = m_PointLights[i]->m_Faces[j].m_vecUnknown4c;
			if ( nr_shadow_rad_override.GetInt() > 0 )
				m_PointLights[i]->m_ShaderData.m_flShadowRadius[j] = nr_shadow_rad_radius.GetFloat() / m_nShadowAtlasWidth;
			else
				m_PointLights[i]->m_ShaderData.m_flShadowRadius[j] = m_PointLights[i]->m_Faces[j].m_flShadowRadius;

			if ( m_PointLights[i]->m_Faces[j].m_bNeedsUpdate )
			{
				m_ShadowUpdateQueue.AddToTail( &m_PointLights[i]->m_Faces[j] );
			}
		}
	}

	for ( int i = 0; i < m_PointLightList0.Count(); i++ )
	{
		if ( !m_PointLightList0[i]->m_bActive )
			continue;

		float flStyle;
		if ( nr_debug_force_lightstyle.GetInt() > 0 )
#ifndef _MSC_VER
			flStyle = GetDebugLightStyleValueInline( nr_debug_force_lightstyle.GetInt() );
#else
			flStyle = GetDebugLightStyleValue( nr_debug_force_lightstyle.GetInt() );
#endif
		else
			flStyle = GetLightStyleValue( m_PointLightList0[i]->m_nLightStyle );

		if ( m_PointLightList0[i]->m_Fades[0].m_bActive )
		{
			m_PointLightList0[i]->m_flRange = gpGlobals->frametime * m_PointLightList0[i]->m_Fades[0].m_flValue + m_PointLightList0[i]->m_flRange;
			m_PointLightList0[i]->m_flRange = MIN( MAX( m_PointLightList0[i]->m_flRange, m_PointLightList0[i]->m_Fades[0].m_flMax ), m_PointLightList0[i]->m_Fades[0].m_flMin );
		}
		if ( m_PointLightList0[i]->m_Fades[1].m_bActive )
		{
			m_PointLightList0[i]->m_flMaxDist = gpGlobals->frametime * m_PointLightList0[i]->m_Fades[1].m_flValue + m_PointLightList0[i]->m_flMaxDist;
			m_PointLightList0[i]->m_flMaxDist = MIN( MAX( m_PointLightList0[i]->m_flMaxDist, m_PointLightList0[i]->m_Fades[1].m_flMax ), m_PointLightList0[i]->m_Fades[1].m_flMin );
		}

		float flRange = m_PointLightList0[i]->m_flRange;
		m_PointLightList0[i]->m_vecUnknown498 = m_PointLightList0[i]->m_vecOrigin - Vector( flRange, flRange, flRange );
		m_PointLightList0[i]->m_vecUnknown4a4 = m_PointLightList0[i]->m_vecOrigin + Vector( flRange, flRange, flRange );

		m_PointLightList0[i]->m_ShaderData.m_vecCenter = m_PointLightList0[i]->m_vecOrigin;
		m_PointLightList0[i]->m_ShaderData.m_vecExtents = s_vecUnit * ( m_PointLightList0[i]->m_flRange * 1.4142135f );
		m_PointLightList0[i]->m_ShaderData.m_vecOrigin = m_PointLightList0[i]->m_vecOrigin;
		m_PointLightList0[i]->m_ShaderData.m_flRange = m_PointLightList0[i]->m_flRange;
		m_PointLightList0[i]->m_ShaderData.m_vecColor = m_PointLightList0[i]->m_vecColor * m_PointLightList0[i]->m_flMaxDist * flStyle;
		m_PointLightList0[i]->m_ShaderData.m_flSpecMul = *(float *)&m_PointLightList0[i]->m_nUnknown34[0];
		m_PointLightList0[i]->m_ShaderData.m_vecAmbient = m_PointLightList0[i]->m_vecUnknown18;
		m_PointLightList0[i]->m_ShaderData.m_vecUnknown60.Init();
		m_PointLightList0[i]->m_ShaderData.m_flNormalBias = nr_shadow_biasoverwrite_generic.GetBool() ? nr_shadow_biasnormaloffset.GetFloat() : m_PointLightList0[i]->m_Faces[0].m_flParams[3];
		m_PointLightList0[i]->m_ShaderData.m_matCookie = m_PointLightList0[i]->m_matCookie;
		for ( int j = 0; j < 6; j++ )
		{
			m_PointLightList0[i]->m_ShaderData.m_matShadow[j] = m_PointLightList0[i]->m_Faces[j].m_matShadow;
			m_PointLightList0[i]->m_ShaderData.m_vecShadowRect[j] = m_PointLightList0[i]->m_Faces[j].m_vecUnknown4c;
			if ( nr_shadow_rad_override.GetInt() > 0 )
				m_PointLightList0[i]->m_ShaderData.m_flShadowRadius[j] = nr_shadow_rad_radius.GetFloat() / m_nShadowAtlasWidth;
			else
				m_PointLightList0[i]->m_ShaderData.m_flShadowRadius[j] = m_PointLightList0[i]->m_Faces[j].m_flShadowRadius;

			if ( m_PointLightList0[i]->m_Faces[j].m_bNeedsUpdate )
			{
				m_ShadowUpdateQueue.AddToTail( &m_PointLightList0[i]->m_Faces[j] );
			}
		}
	}

	if ( !nr_debug_cull_deferred_lights.GetBool() )
	{
		for ( int i = 0; i < m_PointLights.Count(); i++ )
		{
			newLightPoint_t *pLight = m_PointLights[i];
			if ( !pLight->m_bActive )
				continue;

			pLight->m_bDrawnThisFrame = true;
			for ( int j = 0; j < 6; j++ )
			{
				newLightShadowFace_t &face = pLight->m_Faces[j];
				if ( face.m_nShadowType > NEWLIGHT_SHADOW_NONE )
				{
					if ( face.m_nShadowType == NEWLIGHT_SHADOW_STATIC && face.m_bRendered )
						continue;
					face.m_nUpdateCount++;
					face.m_bNeedsUpdate = true;
				}
			}
		}
		for ( int i = 0; i < m_PointLightList0.Count(); i++ )
		{
			newCodeLight_Point_t *pLight = m_PointLightList0[i];
			if ( !pLight->m_bActive )
				continue;

			pLight->m_bDrawnThisFrame = true;
			for ( int j = 0; j < 6; j++ )
			{
				newLightShadowFace_t &face = pLight->m_Faces[j];
				if ( face.m_nShadowType > NEWLIGHT_SHADOW_NONE )
				{
					if ( face.m_nShadowType == NEWLIGHT_SHADOW_STATIC && face.m_bRendered )
						continue;
					face.m_nUpdateCount++;
					face.m_bNeedsUpdate = true;
				}
			}
		}
	}
}

void CNewRenderer::UpdateSpotLights( const CViewSetup &view )
{
	static ConVarRef nr_debug_force_lightstyle( "nr_debug_force_lightstyle" );
	static Vector s_vecUnit( 1.0f, 1.0f, 1.0f );
	static newCodeLight_Spot_t *s_pExpiredLights[NEWRENDERER_MAX_CODE_LIGHTS];

	if ( gb_spot_debug_enabled.GetBool() )
	{
		newLightSpot_t &light = m_SpotLightbf8;
		newLightShadowFace_t &face = light.m_Face;
		Vector vec;

		UTIL_StringToFloatArray( vec.Base(), 3, gb_spot_Pos.GetString() );
		light.m_vecOrigin = vec;
		light.m_flRange = gb_spot_Range.GetFloat();
		UTIL_StringToFloatArray( vec.Base(), 3, gb_spot_Col.GetString() );
		light.m_vecColor = vec;
		UTIL_StringToFloatArray( vec.Base(), 3, gb_spot_ColAmbient.GetString() );
		light.m_vecUnknown18 = vec;
		light.m_flMaxDist = gb_spot_Intensity.GetFloat();
		if ( nr_debug_force_lightstyle.GetInt() > 0 )
		{
			m_PointLight47c.m_flMaxDist *= GetDebugLightStyleValue( nr_debug_force_lightstyle.GetInt() );
		}
		*(float *)&light.m_nUnknown34 = gb_spot_SpecMul.GetFloat();
		light.m_flOuterAngle = DEG2RAD( gb_spot_phi.GetFloat() );
		light.m_flInnerAngle = DEG2RAD( gb_spot_theta.GetFloat() );
		light.m_flUnknown4c = gb_spot_angular.GetFloat();
		light.m_bUnknown50 = false;
		light.m_flUnknown54 = 0.0f;
		light.m_flUnknown58 = 0.0f;
		light.m_flUnknown5c = 0.0f;

		face.m_flParams[1] = gb_spot_shadow_biasdepth.GetFloat();
		face.m_flParams[2] = gb_spot_shadow_bias_slope.GetFloat();
		face.m_flParams[4] = gb_spot_shadow_nearZ.GetFloat();
		face.m_flParams[5] = light.m_flRange;
		face.m_flParams[6] = gb_spot_shadow_fov.GetFloat() > 0.0f ? gb_spot_shadow_fov.GetFloat() : gb_spot_phi.GetFloat();
		face.m_nShadowRes = clamp( gb_spot_shadow_lod.GetInt(), 0, 2 );
		face.m_nIndex = 6;
		face.m_flShadowRadius = m_flDefaultShadowRadius[face.m_nShadowRes];
		face.m_vecOrigin = light.m_vecOrigin;

		UTIL_StringToFloatArray( vec.Base(), 3, gb_spot_dir.GetString() );
		light.m_vecDirection = vec;
		VectorNormalize( light.m_vecDirection );
		Vector vecDir( -light.m_vecDirection.x, -light.m_vecDirection.y, light.m_vecDirection.z );
		VectorAngles( vecDir, face.m_angAngles );
		if ( gb_spot_angles_override.GetBool() )
		{
			UTIL_StringToFloatArray( vec.Base(), 3, gb_spot_angles.GetString() );
			face.m_angAngles.Init( vec.x, vec.y, vec.z );
			AngleVectors( face.m_angAngles, &vecDir );
		}

		newLightShaderData_t &data = light.m_ShaderData;
		Vector vecLightDir = light.m_vecDirection;
		VectorNormalize( vecLightDir );
		data.m_vecCenter = light.m_vecOrigin;
		data.m_vecExtents = s_vecUnit * ( light.m_flRange * 1.4142135f );
		data.m_vecOrigin = light.m_vecOrigin;
		data.m_flRange = light.m_flRange;
		data.m_vecColor = light.m_vecColor * light.m_flMaxDist;
		data.m_flSpecMul = *(float *)&light.m_nUnknown34;
		data.m_vecAmbient = light.m_vecUnknown18;
		data.m_flCosInner = cosf( light.m_flInnerAngle * 0.5f );
		data.m_vecDirection = vecLightDir;
		data.m_flCosOuter = cosf( light.m_flOuterAngle * 0.5f );
		data.m_vecUnknown60.Init();
		data.m_flAngularFalloff = light.m_flUnknown4c;
		data.m_flNormalBias = nr_shadow_biasnormaloffset.GetFloat();
		data.m_matCookie = face.m_matShadow;
		data.m_vecShadowRect[0] = face.m_vecUnknown4c;
		if ( nr_shadow_rad_override.GetInt() > 0 )
			data.m_flShadowRadius[0] = nr_shadow_rad_radius.GetFloat() / m_nShadowAtlasWidth;
		else
			data.m_flShadowRadius[0] = face.m_flShadowRadius;
		data.m_vecCookieFrame.Init( light.m_flUnknown16c, light.m_flUnknown170, light.m_flCookieFrameU, light.m_flCookieFrameV );
	}

	if ( m_SpotLight1068.m_bActive || gb_flashlight_enabled.GetBool() )
	{
		if ( gb_flashlight_debug_mode.GetInt() > 0 )
		{
			UpdateDebugLights();
		}

		newLightSpot_t &light = m_SpotLight1068;
		newLightShadowFace_t &face = light.m_Face;
		newLightShaderData_t &data = light.m_ShaderData;
		Vector vecLightDir = light.m_vecDirection;
		VectorNormalize( vecLightDir );
		data.m_vecCenter = s_vecUnit * ( light.m_flRange * 1.4142135f );
		data.m_vecExtents = s_vecUnit * ( light.m_flRange * 1.4142135f );
		data.m_vecOrigin = light.m_vecOrigin;
		data.m_flRange = light.m_flRange;
		data.m_vecColor = light.m_vecColor * light.m_flMaxDist;
		data.m_flSpecMul = *(float *)&light.m_nUnknown34;
		data.m_vecAmbient = light.m_vecUnknown18;
		data.m_flCosInner = cosf( light.m_flInnerAngle * 0.5f );
		data.m_vecDirection = vecLightDir;
		data.m_flCosOuter = cosf( light.m_flOuterAngle * 0.5f );
		data.m_vecUnknown60.Init( light.m_bUnknown50 ? 1.0f : 0.0f, light.m_flUnknown54, light.m_flUnknown58, light.m_flUnknown5c );
		data.m_flAngularFalloff = light.m_flUnknown4c;
		data.m_flNormalBias = nr_shadow_biasoverwrite_flashlight.GetBool() ? nr_shadow_biasnormaloffset.GetFloat() : gb_flashlight_shadow_bias_normal.GetFloat();
#ifdef OSX
		// Retail copies face.m_matShadow into the light's cookie and shadow projection below and only then recomputes it
		// from this frame's origin and angles (at the end of this block). RenderFlashlightShadowMap renders this frame's
		// shadow map from this frame's origin and angles, so the light reads it through last frame's projection. While the
		// flashlight moves little between frames that is invisible; when it moves a lot in one frame (a long frame, its
		// 1/16 s aim update, its origin leaving a wall) lit surfaces are judged shadowed and go black for that frame.
		// Build this frame's projection first: the same matrix the end of this block makes, one frame earlier.
		{
			VMatrix matView, matProj, matViewProj;
			ComputeViewMatrix( &matView, face.m_vecOrigin, face.m_angAngles );
			MatrixBuildPerspectiveX( matProj, face.m_flParams[6], 1.0f, face.m_flParams[4], face.m_flParams[5] );
			MatrixMultiply( matProj, matView, matViewProj );
			face.m_matShadow = matViewProj;
		}
#endif
#line 3457
		data.m_matCookie = face.m_matShadow;
		data.m_matShadow[0] = face.m_matShadow;
		data.m_vecShadowRect[0] = face.m_vecUnknown4c;
		face.m_vecUnknown4c.Init( 0.0f, 0.0f, 1.0f, 1.0f );
		data.m_flShadowRadius[0] = face.m_flShadowRadius;
		data.m_vecCookieFrame.Init( light.m_flUnknown16c, light.m_flUnknown170, light.m_flCookieFrameU, light.m_flCookieFrameV );

		VMatrix matView, matProj, matViewProj;
		MatrixSetIdentity( matView );
		MatrixSetIdentity( matProj );
		MatrixSetIdentity( matViewProj );
		ComputeViewMatrix( &matView, face.m_vecOrigin, face.m_angAngles );
		MatrixBuildPerspectiveX( matProj, face.m_flParams[6], 1.0f, face.m_flParams[4], face.m_flParams[5] );
		MatrixMultiply( matProj, matView, matViewProj );
		face.m_matShadow = matViewProj;
	}

	int nExpired = 0;
	for ( int i = 0; i < m_SpotLightList1.Count(); i++ )
	{
		if ( m_SpotLightList1[i]->m_flDieTime < gpGlobals->curtime )
		{
			s_pExpiredLights[nExpired++] = m_SpotLightList1[i];
		}
	}
	for ( int i = 0; i < nExpired; i++ )
	{
		RemoveCodeSpotLight( s_pExpiredLights[i] );
		FreeCodeSpotLight( s_pExpiredLights[i] );
	}

	for ( int i = 0; i < m_PointLightList2.Count(); i++ )
	{
		newCodeLight_Point_t *pLight = m_PointLightList2[i];
		pLight->m_vecOrigin = pLight->m_pAttachEntity->GetAbsOrigin() + *reinterpret_cast< Vector * >( pLight->m_nUnknown7a0 );
		for ( int j = 0; j < 6; j++ )
		{
			pLight->m_Faces[j].m_vecOrigin = pLight->m_vecOrigin;
		}
	}

	for ( int i = 0; i < 4; i++ )
	{
		m_VisibleSpotLights0[i].RemoveAll();
	}

	for ( int i = 0; i < m_SpotLights.Count(); i++ )
	{
		if ( !m_SpotLights[i]->m_bActive )
			continue;

		Vector vecLightDir = m_SpotLights[i]->m_vecDirection;
		VectorNormalize( vecLightDir );
		m_SpotLights[i]->m_ShaderData.m_vecCenter = ( m_SpotLights[i]->m_vecUnknown188 + m_SpotLights[i]->m_vecUnknown194 ) * 0.5f;
		m_SpotLights[i]->m_ShaderData.m_vecExtents = m_SpotLights[i]->m_vecUnknown194 - m_SpotLights[i]->m_ShaderData.m_vecCenter;
		m_SpotLights[i]->m_ShaderData.m_vecOrigin = m_SpotLights[i]->m_vecOrigin;
		m_SpotLights[i]->m_ShaderData.m_flRange = m_SpotLights[i]->m_flRange;
		m_SpotLights[i]->m_ShaderData.m_vecColor = m_SpotLights[i]->m_vecColor * m_SpotLights[i]->m_flMaxDist;
		m_SpotLights[i]->m_ShaderData.m_flSpecMul = *(float *)&m_SpotLights[i]->m_nUnknown34;
		m_SpotLights[i]->m_ShaderData.m_vecAmbient = m_SpotLights[i]->m_vecUnknown18;
		m_SpotLights[i]->m_ShaderData.m_flCosInner = cosf( m_SpotLights[i]->m_flInnerAngle * 0.5f );
		m_SpotLights[i]->m_ShaderData.m_vecDirection = vecLightDir;
		m_SpotLights[i]->m_ShaderData.m_flCosOuter = cosf( m_SpotLights[i]->m_flOuterAngle * 0.5f );
		m_SpotLights[i]->m_ShaderData.m_vecUnknown60.Init();
		m_SpotLights[i]->m_ShaderData.m_flAngularFalloff = m_SpotLights[i]->m_flUnknown4c;
		m_SpotLights[i]->m_ShaderData.m_flNormalBias = nr_shadow_biasoverwrite_generic.GetBool() ? nr_shadow_biasnormaloffset.GetFloat() : m_SpotLights[i]->m_Face.m_flParams[3];
		m_SpotLights[i]->m_ShaderData.m_matCookie = m_SpotLights[i]->m_matCookie;
		m_SpotLights[i]->m_ShaderData.m_matShadow[0] = m_SpotLights[i]->m_Face.m_matShadow;
		m_SpotLights[i]->m_ShaderData.m_vecShadowRect[0] = m_SpotLights[i]->m_Face.m_vecUnknown4c;
		if ( nr_shadow_rad_override.GetInt() > 0 )
			m_SpotLights[i]->m_ShaderData.m_flShadowRadius[0] = nr_shadow_rad_radius.GetFloat() / m_nShadowAtlasWidth;
		else
			m_SpotLights[i]->m_ShaderData.m_flShadowRadius[0] = m_SpotLights[i]->m_Face.m_flShadowRadius;

		if ( m_SpotLights[i]->m_bHasCookie )
		{
			if ( !m_SpotLights[i]->m_bCookieScrollMode )
			{
				float flFrame = m_SpotLights[i]->m_flCookieFps * gpGlobals->frametime + m_SpotLights[i]->m_flUnknown178;
				if ( flFrame >= m_SpotLights[i]->m_nCookieFrames )
					flFrame -= m_SpotLights[i]->m_nCookieFrames;
				m_SpotLights[i]->m_flUnknown178 = flFrame;
				m_SpotLights[i]->m_flUnknown16c = ( (int)flFrame % m_SpotLights[i]->m_nCookieFramesX ) * m_SpotLights[i]->m_flCookieFrameU;
				m_SpotLights[i]->m_flUnknown170 = ( (int)flFrame / m_SpotLights[i]->m_nCookieFramesX ) * m_SpotLights[i]->m_flCookieFrameV;
			}
			else
			{
				m_SpotLights[i]->m_flUnknown16c = m_SpotLights[i]->m_flCookieScrollSpeedU * gpGlobals->frametime + m_SpotLights[i]->m_flUnknown16c;
				m_SpotLights[i]->m_flUnknown170 = m_SpotLights[i]->m_flCookieScrollSpeedV * gpGlobals->frametime + m_SpotLights[i]->m_flUnknown170;
			}
		}
		m_SpotLights[i]->m_ShaderData.m_vecCookieFrame.Init( m_SpotLights[i]->m_flUnknown16c, m_SpotLights[i]->m_flUnknown170, m_SpotLights[i]->m_flCookieFrameU, m_SpotLights[i]->m_flCookieFrameV );

		if ( m_SpotLights[i]->m_Face.m_bNeedsUpdate )
		{
			m_ShadowUpdateQueue.AddToTail( &m_SpotLights[i]->m_Face );
		}
	}

	for ( int i = 0; i < m_SpotLightList0.Count(); i++ )
	{
		if ( !m_SpotLightList0[i]->m_bActive )
			continue;

		float flStyle;
		if ( nr_debug_force_lightstyle.GetInt() > 0 )
			flStyle = GetDebugLightStyleValue( nr_debug_force_lightstyle.GetInt() );
		else
			flStyle = GetLightStyleValue( m_SpotLightList0[i]->m_nLightStyle );

		if ( m_SpotLightList0[i]->m_Fades[0].m_bActive )
		{
			m_SpotLightList0[i]->m_flRange = gpGlobals->frametime * m_SpotLightList0[i]->m_Fades[0].m_flValue + m_SpotLightList0[i]->m_flRange;
			m_SpotLightList0[i]->m_flRange = MIN( MAX( m_SpotLightList0[i]->m_flRange, m_SpotLightList0[i]->m_Fades[0].m_flMax ), m_SpotLightList0[i]->m_Fades[0].m_flMin );
		}
		if ( m_SpotLightList0[i]->m_Fades[1].m_bActive )
		{
			m_SpotLightList0[i]->m_flMaxDist = gpGlobals->frametime * m_SpotLightList0[i]->m_Fades[1].m_flValue + m_SpotLightList0[i]->m_flMaxDist;
			m_SpotLightList0[i]->m_flMaxDist = MIN( MAX( m_SpotLightList0[i]->m_flMaxDist, m_SpotLightList0[i]->m_Fades[1].m_flMax ), m_SpotLightList0[i]->m_Fades[1].m_flMin );
		}

		m_SpotLightList0[i]->ComputeBounds();

		Vector vecLightDir = m_SpotLightList0[i]->m_vecDirection;
		VectorNormalize( vecLightDir );
		m_SpotLightList0[i]->m_ShaderData.m_vecCenter = m_SpotLightList0[i]->m_vecOrigin;
		m_SpotLightList0[i]->m_ShaderData.m_vecExtents = s_vecUnit * ( m_SpotLightList0[i]->m_flRange * 1.4142135f );
		m_SpotLightList0[i]->m_ShaderData.m_vecOrigin = m_SpotLightList0[i]->m_vecOrigin;
		m_SpotLightList0[i]->m_ShaderData.m_flRange = m_SpotLightList0[i]->m_flRange;
		m_SpotLightList0[i]->m_ShaderData.m_vecColor = m_SpotLightList0[i]->m_vecColor * m_SpotLightList0[i]->m_flMaxDist * flStyle;
		m_SpotLightList0[i]->m_ShaderData.m_flSpecMul = *(float *)&m_SpotLightList0[i]->m_nUnknown34;
		m_SpotLightList0[i]->m_ShaderData.m_vecAmbient = m_SpotLightList0[i]->m_vecUnknown18;
		m_SpotLightList0[i]->m_ShaderData.m_flCosInner = cosf( m_SpotLightList0[i]->m_flInnerAngle * 0.5f );
		m_SpotLightList0[i]->m_ShaderData.m_vecDirection = vecLightDir;
		m_SpotLightList0[i]->m_ShaderData.m_flCosOuter = cosf( m_SpotLightList0[i]->m_flOuterAngle * 0.5f );
		m_SpotLightList0[i]->m_ShaderData.m_vecUnknown60.Init();
		m_SpotLightList0[i]->m_ShaderData.m_flAngularFalloff = m_SpotLightList0[i]->m_flUnknown4c;
		m_SpotLightList0[i]->m_ShaderData.m_flNormalBias = nr_shadow_biasoverwrite_generic.GetBool() ? nr_shadow_biasnormaloffset.GetFloat() : m_SpotLightList0[i]->m_Face.m_flParams[3];
		m_SpotLightList0[i]->m_ShaderData.m_matCookie = m_SpotLightList0[i]->m_matCookie;
		m_SpotLightList0[i]->m_ShaderData.m_matShadow[0] = m_SpotLightList0[i]->m_Face.m_matShadow;
		m_SpotLightList0[i]->m_ShaderData.m_vecShadowRect[0] = m_SpotLightList0[i]->m_Face.m_vecUnknown4c;
		if ( nr_shadow_rad_override.GetInt() > 0 )
			m_SpotLightList0[i]->m_ShaderData.m_flShadowRadius[0] = nr_shadow_rad_radius.GetFloat() / m_nShadowAtlasWidth;
		else
			m_SpotLightList0[i]->m_ShaderData.m_flShadowRadius[0] = m_SpotLightList0[i]->m_Face.m_flShadowRadius;

		if ( m_SpotLightList0[i]->m_bHasCookie )
		{
			if ( !m_SpotLightList0[i]->m_bCookieScrollMode )
			{
				float flFrame = m_SpotLightList0[i]->m_flCookieFps * gpGlobals->frametime + m_SpotLightList0[i]->m_flUnknown178;
				if ( flFrame >= m_SpotLightList0[i]->m_nCookieFrames )
					flFrame -= m_SpotLightList0[i]->m_nCookieFrames;
				m_SpotLightList0[i]->m_flUnknown178 = flFrame;
				m_SpotLightList0[i]->m_flUnknown16c = ( (int)flFrame % m_SpotLightList0[i]->m_nCookieFramesX ) * m_SpotLightList0[i]->m_flCookieFrameU;
				m_SpotLightList0[i]->m_flUnknown170 = ( (int)flFrame / m_SpotLightList0[i]->m_nCookieFramesX ) * m_SpotLightList0[i]->m_flCookieFrameV;
			}
			else
			{
				m_SpotLightList0[i]->m_flUnknown16c = m_SpotLightList0[i]->m_flCookieScrollSpeedU * gpGlobals->frametime + m_SpotLightList0[i]->m_flUnknown16c;
				m_SpotLightList0[i]->m_flUnknown170 = m_SpotLightList0[i]->m_flCookieScrollSpeedV * gpGlobals->frametime + m_SpotLightList0[i]->m_flUnknown170;
			}
		}
		m_SpotLightList0[i]->m_ShaderData.m_vecCookieFrame.Init( m_SpotLightList0[i]->m_flUnknown16c, m_SpotLightList0[i]->m_flUnknown170, m_SpotLightList0[i]->m_flCookieFrameU, m_SpotLightList0[i]->m_flCookieFrameV );

		if ( m_SpotLightList0[i]->m_Face.m_bNeedsUpdate )
		{
			m_ShadowUpdateQueue.AddToTail( &m_SpotLightList0[i]->m_Face );
		}
	}

	if ( !nr_debug_cull_deferred_lights.GetBool() )
	{
		for ( int i = 0; i < m_SpotLights.Count(); i++ )
		{
			newLightSpot_t *pLight = m_SpotLights[i];
			if ( !pLight->m_bActive )
				continue;

			pLight->m_bDrawnThisFrame = true;
			if ( pLight->m_Face.m_nShadowType > NEWLIGHT_SHADOW_NONE )
			{
				if ( pLight->m_Face.m_nShadowType == NEWLIGHT_SHADOW_STATIC && pLight->m_Face.m_bRendered )
					continue;
				pLight->m_Face.m_nUpdateCount++;
				pLight->m_Face.m_bNeedsUpdate = true;
			}
		}
		for ( int i = 0; i < m_SpotLightList0.Count(); i++ )
		{
			newCodeLight_Spot_t *pLight = m_SpotLightList0[i];
			if ( !pLight->m_bActive )
				continue;

			pLight->m_bDrawnThisFrame = true;
			if ( pLight->m_Face.m_nShadowType > NEWLIGHT_SHADOW_NONE )
			{
				if ( pLight->m_Face.m_nShadowType == NEWLIGHT_SHADOW_STATIC && pLight->m_Face.m_bRendered )
					continue;
				pLight->m_Face.m_nUpdateCount++;
				pLight->m_Face.m_bNeedsUpdate = true;
			}
		}
	}
}

void CNewRenderer::UpdatePerFrame( const CViewSetup &view )
{
	VPROF_BUDGET( "CNewRenderer::UpdatePerFrame", "DEFERRED_LIGHTS" );

	static ConVarRef r_gbuffer_disable( "r_gbuffer_disable" );
	if ( !m_bUnknown40c || r_gbuffer_disable.GetBool() )
		return;

	switch ( nr_allow_hammer_nerfs_4ways.GetInt() )
	{
	case 1:
		m_bUnknown01c[0] = m_nNerf4Ways > 0;
		break;
	case 2:
		m_bUnknown01c[0] = true;
		break;
	default:
		m_bUnknown01c[0] = false;
		break;
	}

	switch ( nr_allow_hammer_nerfs.GetInt() )
	{
	case 1:
		m_bUnknown01c[1] = m_nGbufferOnSecondaryCams > 0;
		m_bUnknown01c[2] = m_nGbufferOnRefractions != 0;
		m_bUnknown01c[3] = m_nGbufferOnReflections != 0;
		break;
	case 2:
		m_bUnknown01c[1] = true;
		m_bUnknown01c[2] = true;
		m_bUnknown01c[3] = true;
		break;
	default:
		m_bUnknown01c[1] = false;
		m_bUnknown01c[2] = false;
		m_bUnknown01c[3] = false;
		break;
	}

	if ( m_bUnknown424 )
	{
		m_bUnknown425 = !m_bUnknown01c[1];
		m_bUnknown427 = !m_bUnknown01c[2] && nr_gbuffer_for_refraction_enabled.GetBool();
		m_bUnknown426 = !m_bUnknown01c[3] && nr_gbuffer_for_reflection_enabled.GetBool();
	}
	else
	{
		m_bUnknown425 = false;
		m_bUnknown426 = false;
		m_bUnknown427 = false;
	}

	static ConVarRef nr_fps_spam( "nr_fps_spam" );
	static NRPerfStats_t s_Stats( "DefLights UpdatePerFrame" );
	s_Stats.Start();
	UpdatePointLights( view );
	UpdateSpotLights( view );
	s_Stats.End();
	if ( nr_fps_spam.GetInt() > 0 )
		DevMsg( " %s - ms : %g  Avg: %g \n", s_Stats.m_szName, s_Stats.m_flLast, s_Stats.m_flAvg );
}

void CNewRenderer::GetLightPreset( const char *pszName, color32 *pColor, float *pIntensity, int *pStyle )
{
	static Color s_DefaultColor( 255, 0, 255, 255 );

	bool bFound = false;
	if ( m_pLightPresets )
	{
		KeyValues *pPreset = m_pLightPresets->FindKey( pszName );
		if ( pPreset )
		{
			bFound = true;
			if ( pColor )
			{
				KeyValues *pKey = pPreset->FindKey( "color" );
				if ( pKey )
					*reinterpret_cast< Color * >( pColor ) = pKey->GetColor();
				else
					*reinterpret_cast< Color * >( pColor ) = s_DefaultColor;
			}
			if ( pIntensity )
			{
				KeyValues *pKey = pPreset->FindKey( "intensity" );
				if ( pKey )
					*pIntensity = pKey->GetFloat();
				else
					*pIntensity = 2048.0f;
			}
			if ( pStyle )
			{
				KeyValues *pKey = pPreset->FindKey( "style" );
				if ( pKey )
				{
					const char *pszStyle = pKey->GetString();
					if ( !stricmp( "NORMAL", pszStyle ) )
						*pStyle = 0;
					else if ( !stricmp( "FLICKER", pszStyle ) )
						*pStyle = 1;
					else if ( !stricmp( "SLOW STRONG PULSE", pszStyle ) )
						*pStyle = 2;
					else if ( !stricmp( "CANDLE 1", pszStyle ) )
						*pStyle = 3;
					else if ( !stricmp( "FAST STROBE", pszStyle ) )
						*pStyle = 4;
					else if ( !stricmp( "GENTLE PULSE", pszStyle ) )
						*pStyle = 5;
					else if ( !stricmp( "FLICKER", pszStyle ) )
						*pStyle = 6;
					else if ( !stricmp( "CANDLE 2", pszStyle ) )
						*pStyle = 7;
					else if ( !stricmp( "CANDLE 3", pszStyle ) )
						*pStyle = 8;
					else if ( !stricmp( "SLOW STROBE", pszStyle ) )
						*pStyle = 9;
					else if ( !stricmp( "FLUORESCENT FLICKER", pszStyle ) )
						*pStyle = 10;
					else if ( !stricmp( "SLOW PULSE NOT FADE TO BLACK", pszStyle ) )
						*pStyle = 11;
					else if ( !stricmp( "UNDERWATER LIGHT MUTATION", pszStyle ) )
						*pStyle = 12;
					else
						*pStyle = 0;
				}
				else
				{
					*pStyle = 0;
				}
			}
		}
	}

	if ( !bFound )
	{
		if ( pColor )
			*reinterpret_cast< Color * >( pColor ) = s_DefaultColor;
		if ( pIntensity )
			*pIntensity = 2048.0f;
		if ( pStyle )
			*pStyle = 0;
	}
}

void CNewRenderer::UpdateWholeSceneStats()
{
	static ConVarRef nr_fps_spam( "nr_fps_spam" );
	static NRPerfStats_t s_Stats( "WholeScene" );
	s_Stats.End();
	if ( nr_fps_spam.GetInt() > 0 )
		DevMsg( " %s - ms : %g  Avg: %g \n", s_Stats.m_szName, s_Stats.m_flLast, s_Stats.m_flAvg );
	s_Stats.Start();
}

void CNewRenderer::RenderFlashlightShadowMap()
{
	newLightShadowFace_t &face = m_SpotLight1068.m_Face;
	if ( face.m_nShadowType == NEWLIGHT_SHADOW_NONE )
		return;

	CMatRenderContextPtr pRenderContext( materials );

	Vector4D vecRect = face.m_vecUnknown4c;
	float flSize = vecRect.z - vecRect.x;
	CViewSetup shadowView;
	shadowView.x = vecRect.x * 1024.0f;
	shadowView.y = vecRect.y * 1024.0f;
	shadowView.width = flSize * 1024.0f;
	shadowView.height = flSize * 1024.0f;
	shadowView.m_flAspectRatio = 1.0f;
	shadowView.m_bRenderToSubrectOfLargerScreen = false;
	shadowView.origin = face.m_vecOrigin;
	shadowView.angles = face.m_angAngles;
	shadowView.fov = face.m_flParams[6];
	shadowView.zNear = face.m_flParams[4];
	shadowView.zFar = face.m_flParams[5];
	shadowView.m_bDoBloomAndToneMapping = false;

	float flDepthBias = gb_flashlight_shadow_biasdepth.GetFloat();
	float flSlopeBias = gb_flashlight_shadow_bias_slope.GetFloat();
	if ( nr_shadow_biasoverwrite_flashlight.GetBool() )
	{
		flDepthBias = nr_shadow_biasdepth.GetFloat();
		flSlopeBias = nr_shadow_biasslope.GetFloat();
	}
	pRenderContext->SetShadowDepthBiasFactors( flSlopeBias, flDepthBias );
	pRenderContext->CullMode( MATERIAL_CULLMODE_CCW );
	view->UpdateDeferredShadowDepthTexture( m_ShadowMapFlashlightRT, m_ShadowMapFlashlight, shadowView, true, true, true, false, true, true, false, true );
	pRenderContext->Flush( false );
}

void CNewRenderer::UpdateDebugLights()
{
	static ConVarRef nr_debug_force_lightstyle( "nr_debug_force_lightstyle" );
	static float s_flSqrt2 = sqrtf( 2.0f );
	(void)s_flSqrt2;
	newLightSpot_t &light = m_SpotLight1068;
	newLightShadowFace_t &face = light.m_Face;
	float vec[3];

	light.m_flRange = gb_flashlight_Range.GetFloat();
	UTIL_StringToFloatArray( vec, 3, gb_flashlight_Col.GetString() );
	light.m_vecColor.x = GammaToLinearFullRange( vec[0] / 255.0f );
	light.m_vecColor.y = GammaToLinearFullRange( vec[1] / 255.0f );
	light.m_vecColor.z = GammaToLinearFullRange( vec[2] / 255.0f );
	UTIL_StringToFloatArray( vec, 3, gb_flashlight_ColAmbient.GetString() );
	light.m_vecUnknown18.x = GammaToLinearFullRange( vec[0] / 255.0f );
	light.m_vecUnknown18.y = GammaToLinearFullRange( vec[1] / 255.0f );
	light.m_vecUnknown18.z = GammaToLinearFullRange( vec[2] / 255.0f );
	light.m_flMaxDist = gb_flashlight_Intensity.GetFloat();
	if ( nr_debug_force_lightstyle.GetInt() > 0 )
	{
#ifndef _MSC_VER
		m_PointLight47c.m_flMaxDist *= GetDebugLightStyleValueInline( nr_debug_force_lightstyle.GetInt() );
#else
		m_PointLight47c.m_flMaxDist *= GetDebugLightStyleValue( nr_debug_force_lightstyle.GetInt() );
#endif
	}
	*(float *)&light.m_nUnknown34 = gb_flashlight_SpecMul.GetFloat();
	light.m_flOuterAngle = DEG2RAD( gb_flashlight_phi.GetFloat() );
	light.m_flInnerAngle = DEG2RAD( gb_flashlight_theta.GetFloat() );
	light.m_flUnknown4c = gb_flashlight_angular.GetFloat();
	light.m_flUnknown54 = gb_flashlight_oldfalloff_quad.GetFloat();
	light.m_flUnknown58 = gb_flashlight_oldfalloff_linear.GetFloat();
	light.m_flUnknown5c = gb_flashlight_oldfalloff_const.GetFloat();

	face.m_flParams[1] = gb_flashlight_shadow_biasdepth.GetFloat();
	face.m_flParams[2] = gb_flashlight_shadow_bias_slope.GetFloat();
	face.m_flParams[5] = light.m_flRange;
	face.m_flParams[6] = gb_flashlight_shadow_fov.GetFloat() > 0.0f ? gb_flashlight_shadow_fov.GetFloat() : gb_flashlight_phi.GetFloat();
	face.m_flShadowRadius = gb_flashlight_shadow_radius.GetFloat() / m_nShadowAtlasWidth;
	face.m_nShadowType = NEWLIGHT_SHADOW_DYNAMIC;
	face.m_bState[0] = false;
	face.m_bState[1] = true;
	face.m_bState[2] = false;
	face.m_bState[3] = true;
	face.m_bState[4] = true;
}

class CTraceFilterSkipPlayerAndViewModelNew : public CTraceFilter
{
public:
	CTraceFilterSkipPlayerAndViewModelNew( C_BasePlayer *pPlayer, bool bTracePlayers )
	{
		m_pPlayer = pPlayer;
		m_bSkipPlayers = !bTracePlayers;

		{
			m_pLowerBody = NULL;
		}
	}

	virtual bool ShouldHitEntity( IHandleEntity *pServerEntity, int contentsMask )
	{
		// Test against the vehicle too?
		// FLASHLIGHTFIXME: how do you know that you are actually inside of the vehicle?
		C_BaseEntity *pEntity = EntityFromEntityHandle( pServerEntity );
		if ( !pEntity )
			return true;

		if ( ( ToBaseViewModel( pEntity ) != NULL ) ||
			 pEntity == m_pPlayer ||
			 pEntity == m_pLowerBody ||
			 ( m_bSkipPlayers && pEntity->IsPlayer() ) ||
			 pEntity->GetCollisionGroup() == COLLISION_GROUP_DEBRIS ||
			 pEntity->GetCollisionGroup() == COLLISION_GROUP_INTERACTIVE_DEBRIS )
		{
			return false;
		}

		return true;
	}

private:
	C_BaseEntity *m_pPlayer;
	C_BaseEntity *m_pLowerBody;
	bool m_bSkipPlayers;
};


void CNewRenderer::UpdateFlashlight( const Vector &vecPos, C_BasePlayer *pPlayer, const Vector &vecForward, const Vector &vecRight, const Vector &vecUp )
{
	float flCurTime = gpGlobals->curtime;

	float flAxesDelta = flCurTime - m_FlashlightAxesUpdate.m_flLastTime;
	if ( flAxesDelta >= m_FlashlightAxesUpdate.m_flInterval )
	{
		m_FlashlightAxesPrev = m_FlashlightAxesTarget;
		Vector vecDir;
		int nRandX = rand();
		int nRandY = rand();
		int nRandZ = rand();
		vecDir.x = vecForward.x + ( nRandX * ( 2.0f / VALVE_RAND_MAX ) - 1.0f ) * ( 3.0f / 2048.0f );
		vecDir.y = vecForward.y + ( nRandY * ( 2.0f / VALVE_RAND_MAX ) - 1.0f ) * ( 3.0f / 2048.0f );
		vecDir.z = vecForward.z + ( nRandZ * ( 2.0f / VALVE_RAND_MAX ) - 1.0f ) * ( 3.0f / 2048.0f );
		VectorNormalize( vecDir );
		m_FlashlightAxesTarget.m_vecForward = vecDir;
		m_FlashlightAxesTarget.m_vecRight = vecRight;
		m_FlashlightAxesTarget.m_vecUp = vecUp;
		m_FlashlightAxesUpdate.m_flLastTime = flCurTime;
	}

	if ( flAxesDelta >= m_FlashlightAxesUpdate.m_flInterval * 2.0f )
	{
		m_FlashlightAxesPrev = m_FlashlightAxesTarget;
		flAxesDelta = 0.0f;
	}
	float flAxesFrac = flAxesDelta / m_FlashlightAxesUpdate.m_flInterval;
	flAxesFrac -= floor( flAxesFrac );
	Vector vecFwd, vecRt, vecUpAxis;
	VectorLerp( m_FlashlightAxesPrev.m_vecForward, m_FlashlightAxesTarget.m_vecForward, flAxesFrac, vecFwd );
	VectorLerp( m_FlashlightAxesPrev.m_vecRight, m_FlashlightAxesTarget.m_vecRight, flAxesFrac, vecRt );
	VectorLerp( m_FlashlightAxesPrev.m_vecUp, m_FlashlightAxesTarget.m_vecUp, flAxesFrac, vecUpAxis );

	float flSpeedDelta = flCurTime - m_FlashlightSpeedUpdate.m_flLastTime;
	if ( flSpeedDelta >= m_FlashlightSpeedUpdate.m_flInterval )
	{
		m_flFlashlightSpeedPrev = m_flFlashlightSpeedTarget;
		m_flFlashlightSpeedTarget = Min( pPlayer->GetAbsVelocity().Length2D(), 320.0f );
		if ( !( pPlayer->GetFlags() & FL_ONGROUND ) )
			m_flFlashlightSpeedTarget = 0.0f;
		m_FlashlightSpeedUpdate.m_flLastTime = flCurTime;
	}

	if ( flSpeedDelta >= m_FlashlightSpeedUpdate.m_flInterval * 2.0f )
	{
		m_flFlashlightSpeedPrev = m_flFlashlightSpeedTarget;
		flSpeedDelta = 0.0f;
	}
	float flSpeedFrac = flSpeedDelta / m_FlashlightSpeedUpdate.m_flInterval;
	flSpeedFrac -= floor( flSpeedFrac );
	float flSpeed = Lerp( flSpeedFrac, m_flFlashlightSpeedPrev, m_flFlashlightSpeedTarget );

	Vector vecOffset;
	if ( pPlayer->IsDucked() )
		vecOffset = vecUpAxis * gb_flashlight_PosY_Crouch.GetFloat() + vecRt * gb_flashlight_PosX_Crouch.GetFloat() + vecFwd * gb_flashlight_PosZ_Crouch.GetFloat();
	else
		vecOffset = vecUpAxis * gb_flashlight_PosY.GetFloat() + vecRt * gb_flashlight_PosX.GetFloat() + vecFwd * gb_flashlight_PosZ.GetFloat();

	CTraceFilterSkipPlayerAndViewModelNew traceFilter( pPlayer, true );
	Vector vecOrigin = vecPos;
	if ( pPlayer->GetMoveType() != MOVETYPE_LADDER )
	{
		vecOrigin = vecPos + vecOffset;
		trace_t tr;
		UTIL_TraceHull( pPlayer->GetRenderOrigin() + pPlayer->GetViewOffset(), vecOrigin, Vector( -2, -2, -2 ), Vector( 2, 2, 2 ), MASK_SOLID, &traceFilter, &tr );
		if ( tr.fraction < 1.0f || tr.allsolid || tr.startsolid )
			vecOrigin = tr.endpos;
	}

	float flSpeedScale = Min( flSpeed * ( 1.0f / 320.0f ), 1.0f );
	double flSpeedScaleSq = (double)flSpeedScale * (double)flSpeedScale;
	float flBobScale = FastSqrt( flSpeedScale * 0.31640625f );
	float flBreath = sin( flCurTime * 2.0f ) * 0.09375f;
	float flBobUp = ( flBreath + 2.0f ) + Lerp( (float)flSpeedScaleSq, (float)abs( cos( flCurTime * 0.25f ) ) - 0.5f, (float)abs( cos( flCurTime * 8.75f ) ) - 0.5f ) * flBobScale;
	float flBobRight = (float)( Lerp( flSpeedScaleSq, sin( flCurTime * 0.25f ), sin( flCurTime * 8.75f ) ) * flBobScale ) + 0.5f;

	newLightSpot_t &light = m_SpotLight1068;
	newLightShadowFace_t &face = light.m_Face;
	Vector vecDir = vecFwd * 8.0f + vecRt * flBobRight + vecUpAxis * flBobUp;
	light.m_vecOrigin = vecOrigin;
	face.m_vecOrigin = vecOrigin;
	VectorNormalize( vecDir );
	light.m_vecDirection = vecDir;
	{
		QAngle angles;
		VectorAngles( vecDir, angles );
		face.m_angAngles = angles;
	}

	if ( gb_flashlight_debug_mode.GetInt() > 1 )
	{
		Vector vecTemp;
		UTIL_StringToFloatArray( vecTemp.Base(), 3, gb_flashlight_pos.GetString() );
		light.m_vecOrigin = vecTemp;
		face.m_vecOrigin = vecTemp;
	}

	if ( gb_flashlight_angles_override.GetInt() == 1 )
	{
		Vector vecTemp;
		UTIL_StringToFloatArray( vecTemp.Base(), 3, gb_flashlight_angles.GetString() );
		VectorNormalize( vecTemp );
		light.m_vecDirection = vecTemp;
		QAngle angles;
		VectorAngles( vecTemp, angles );
		face.m_angAngles = angles;
	}
	else if ( gb_flashlight_angles_override.GetInt() == 2 )
	{
		Vector vecTemp;
		UTIL_StringToFloatArray( vecTemp.Base(), 3, gb_flashlight_angles.GetString() );
		face.m_angAngles.x = vecTemp.x;
		face.m_angAngles.y = vecTemp.y;
		face.m_angAngles.z = vecTemp.z;
		Vector vecDebugDir;
		AngleVectors( QAngle( face.m_angAngles ), &vecDebugDir );
		vecDebugDir.NormalizeInPlace();
		light.m_vecDirection = vecDebugDir.Normalized();
	}

	face.m_flParams[4] = gb_flashlight_shadow_nearZ.GetFloat();
}

void CNewRenderer::DrawPointLights( const CViewSetup &view, CMatRenderContextPtr &pRenderContext )
{
	static ConVarRef nr_debug_force_lightstyle( "nr_debug_force_lightstyle" );
	static float flSqrt2 = sqrt( 2.0f );

	bool bShadows = m_bShadowRenderTargetsReady && ( nr_shadow_quality.GetInt() > 0 );

	pRenderContext->CullMode( MATERIAL_CULLMODE_CCW );
	for ( int i = 0; i < 4; i++ )
	{
		if ( !m_VisiblePointLights0[i].Count() )
			continue;

		if ( !nr_debug_lights_mesh.GetBool() )
		{
			switch ( i )
			{
			case 0:
				pRenderContext->Bind( m_pPointLightMaterials[0] );
				break;
			case 1:
				pRenderContext->Bind( bShadows ? m_pPointLightMaterials[1] : m_pPointLightMaterials[0] );
				break;
			case 2:
				pRenderContext->Bind( bShadows ? m_pPointLightMaterials[2] : m_pPointLightMaterials[0] );
				break;
			case 3:
				pRenderContext->Bind( bShadows ? m_pPointLightMaterials[3] : m_pPointLightMaterials[0] );
				break;
			}
		}
		else
		{
			pRenderContext->Bind( m_pDebugModeMaterial );
		}

		for ( int j = 0; j < m_VisiblePointLights0[i].Count(); j++ )
		{
			if ( i == 2 || i == 3 )
				pRenderContext->SetGBufferTexLightSpec( m_VisiblePointLights0[i][j]->m_CookieTexture );
#ifdef _MSC_VER
			memmove( &m_GBufferState.m_Light, &m_VisiblePointLights0[i][j]->m_ShaderData, sizeof( newLightShaderData_t ) );
#else
			memcpy( &m_GBufferState.m_Light, &m_VisiblePointLights0[i][j]->m_ShaderData, sizeof( newLightShaderData_t ) );
#endif
			pRenderContext->SetGBufferState( m_GBufferState );
			m_pLightMesh0->Draw();
			m_VisiblePointLights0[i][j]->m_bDrawnThisFrame = false;
		}
	}

	pRenderContext->CullMode( MATERIAL_CULLMODE_NONE );
	for ( int i = 0; i < 4; i++ )
	{
		if ( !m_VisiblePointLights1[i].Count() )
			continue;

		if ( !nr_debug_lights_mesh.GetBool() )
		{
			switch ( i )
			{
			case 0:
				pRenderContext->Bind( m_pPointLightInsideMaterials[0] );
				break;
			case 1:
				pRenderContext->Bind( bShadows ? m_pPointLightInsideMaterials[1] : m_pPointLightInsideMaterials[0] );
				break;
			case 2:
				pRenderContext->Bind( bShadows ? m_pPointLightInsideMaterials[2] : m_pPointLightInsideMaterials[0] );
				break;
			case 3:
				pRenderContext->Bind( bShadows ? m_pPointLightInsideMaterials[3] : m_pPointLightInsideMaterials[0] );
				break;
			}
		}

		for ( int j = 0; j < m_VisiblePointLights1[i].Count(); j++ )
		{
			if ( i == 2 || i == 3 )
				pRenderContext->SetGBufferTexLightSpec( m_VisiblePointLights1[i][j]->m_CookieTexture );
#ifdef _MSC_VER
			memmove( &m_GBufferState.m_Light, &m_VisiblePointLights1[i][j]->m_ShaderData, sizeof( newLightShaderData_t ) );
#else
			memcpy( &m_GBufferState.m_Light, &m_VisiblePointLights1[i][j]->m_ShaderData, sizeof( newLightShaderData_t ) );
#endif
			pRenderContext->SetGBufferState( m_GBufferState );
			m_pLightMesh2->Draw();
			m_VisiblePointLights1[i][j]->m_bDrawnThisFrame = false;
		}
	}
}

void CNewRenderer::DrawSpotLights( const CViewSetup &view, CMatRenderContextPtr &pRenderContext )
{
	static float flSqrt2 = sqrt( 2.0f );

	bool bShadows = m_bShadowRenderTargetsReady && ( nr_shadow_quality.GetInt() > 0 );

	pRenderContext->CullMode( MATERIAL_CULLMODE_NONE );
	if ( m_SpotLight1068.m_bActive || gb_flashlight_enabled.GetBool() )
	{
		pRenderContext->Bind( m_pFlashlightMaterial );
		pRenderContext->SetGBufferShadowMap( m_ShadowMapFlashlight );
		pRenderContext->SetGBufferTexLightSpec( m_FlashlightTexture );
#ifdef _MSC_VER
		memmove( &m_GBufferState.m_Light, &m_SpotLight1068.m_ShaderData, sizeof( newLightShaderData_t ) );
#else
		memcpy( &m_GBufferState.m_Light, &m_SpotLight1068.m_ShaderData, sizeof( newLightShaderData_t ) );
#endif
		pRenderContext->SetGBufferState( m_GBufferState );
		m_pLightMesh2->Draw();
		pRenderContext->SetGBufferShadowMap( m_ShadowMap );
	}

	if ( gb_spot_debug_enabled.GetBool() )
	{
		bool bDbgShad = bShadows && gb_spot_shadow_debug_enabled.GetBool();
		pRenderContext->Bind( bDbgShad ? m_pSpotLightInsideMaterials[1] : m_pSpotLightInsideMaterials[0] );
#ifdef _MSC_VER
		memmove( &m_GBufferState.m_Light, &m_SpotLightbf8.m_ShaderData, sizeof( newLightShaderData_t ) );
#else
		memcpy( &m_GBufferState.m_Light, &m_SpotLightbf8.m_ShaderData, sizeof( newLightShaderData_t ) );
#endif
		pRenderContext->SetGBufferState( m_GBufferState );
		m_pLightMesh2->Draw();
	}

	pRenderContext->CullMode( MATERIAL_CULLMODE_CCW );
	for ( int i = 0; i < 4; i++ )
	{
		if ( !m_VisibleSpotLights0[i].Count() )
			continue;

		if ( !nr_debug_lights_mesh.GetBool() )
		{
			switch ( i )
			{
			case 0:
				pRenderContext->Bind( m_pSpotLightMaterials[0] );
				break;
			case 1:
				pRenderContext->Bind( bShadows ? m_pSpotLightMaterials[1] : m_pSpotLightMaterials[0] );
				break;
			case 2:
				pRenderContext->Bind( bShadows ? m_pSpotLightMaterials[2] : m_pSpotLightMaterials[0] );
				break;
			case 3:
				pRenderContext->Bind( bShadows ? m_pSpotLightMaterials[3] : m_pSpotLightMaterials[0] );
				break;
			default:
				break;
			}
		}
		else
		{
			pRenderContext->Bind( m_pDebugModeMaterial );
		}

		for ( int j = 0; j < m_VisibleSpotLights0[i].Count(); j++ )
		{
			if ( i == 2 || i == 3 )
				pRenderContext->SetGBufferTexLightSpec( m_VisibleSpotLights0[i][j]->m_CookieTexture );
#ifdef _MSC_VER
			memmove( &m_GBufferState.m_Light, &m_VisibleSpotLights0[i][j]->m_ShaderData, sizeof( newLightShaderData_t ) );
#else
			memcpy( &m_GBufferState.m_Light, &m_VisibleSpotLights0[i][j]->m_ShaderData, sizeof( newLightShaderData_t ) );
#endif
			pRenderContext->SetGBufferState( m_GBufferState );
			m_pLightMesh1->Draw();
			m_VisibleSpotLights0[i][j]->m_bDrawnThisFrame = false;
		}
	}

	pRenderContext->CullMode( MATERIAL_CULLMODE_NONE );
	for ( int i = 0; i < 4; i++ )
	{
		if ( !m_VisibleSpotLights1[i].Count() )
			continue;

		if ( !nr_debug_lights_mesh.GetBool() )
		{
			switch ( i )
			{
			case 0:
				pRenderContext->Bind( m_pSpotLightInsideMaterials[0] );
				break;
			case 1:
				pRenderContext->Bind( bShadows ? m_pSpotLightInsideMaterials[1] : m_pSpotLightInsideMaterials[0] );
				break;
			case 2:
				pRenderContext->Bind( bShadows ? m_pSpotLightInsideMaterials[2] : m_pSpotLightInsideMaterials[0] );
				break;
			case 3:
				pRenderContext->Bind( bShadows ? m_pSpotLightInsideMaterials[3] : m_pSpotLightInsideMaterials[0] );
				break;
			}
		}

		for ( int j = 0; j < m_VisibleSpotLights1[i].Count(); j++ )
		{
			if ( i == 2 || i == 3 )
				pRenderContext->SetGBufferTexLightSpec( m_VisibleSpotLights1[i][j]->m_CookieTexture );
#ifdef _MSC_VER
			memmove( &m_GBufferState.m_Light, &m_VisibleSpotLights1[i][j]->m_ShaderData, sizeof( newLightShaderData_t ) );
#else
			memcpy( &m_GBufferState.m_Light, &m_VisibleSpotLights1[i][j]->m_ShaderData, sizeof( newLightShaderData_t ) );
#endif
			pRenderContext->SetGBufferState( m_GBufferState );
			m_pLightMesh2->Draw();
			m_VisibleSpotLights1[i][j]->m_bDrawnThisFrame = false;
		}
	}
}

void CNewRenderer::RenderLightBuffer( CViewSetup &view, bool bMainView, int nPass, int nUnused, bool *pUnused )
{
	VPROF_BUDGET( "CNewRenderer::RenderLightBuffer", "DEFERRED_LIGHTS" );
	UpdateWholeSceneStats();
	m_GBufferState.m_bEnabled = false;
	DrawEditorSelection( view, bMainView, nPass );

	CMatRenderContextPtr pRenderContext( materials );
	pRenderContext->SetGBufferState( g_NewRenderer.m_GBufferState );

	static ConVarRef nr_fps_spam( "nr_fps_spam" );
	static NRPerfStats_t s_Stats( "LightBuffer RenderPass" );
	static NRPerfStats_t s_StatsSecondary( "LightBuffer RenderPass SecondaryCam" );

	float flAspectRatio = view.m_flAspectRatio;
	if ( bMainView )
	{
		pRenderContext->SetGBufferTexDepth( m_GBufDepthRT );
		pRenderContext->SetGBufferTexNormal( m_GBufNormal );
		pRenderContext->SetGBufferTexLightRim( m_GBufWarp );
		pRenderContext->SetGBufferShadowMap( m_ShadowMap );
		if ( !m_bUnknown40c )
			return;

		if ( view.width != m_GBufLightDiff->GetActualWidth() || view.height != m_GBufLightDiff->GetActualHeight() )
		{
			DevMsg( "ERROR!! - Main View NewLights will only work with FullScreen RT - %d : %d : %d \n", view.width, view.height, nPass );
			pRenderContext->SetGBufferMode( (GPU_GBUFFER_MODES_TYPE_T)2 );
			pRenderContext->SetGBufferState( g_NewRenderer.m_GBufferState );
			g_CascadeLightManager.DisableCSM( false );
			return;
		}

		s_Stats.Start();
		pRenderContext->PushRenderTargetAndViewport( m_GBufLightDiff, m_GBufDepth, 0, 0, view.width, view.height );
		pRenderContext->SetRenderTargetEx( 1, m_GBufLightSpec );
		pRenderContext->SetRenderTargetEx( 2, m_GBufLightRim );
	}
	else
	{
		pRenderContext->SetGBufferTexDepth( m_GBufDepthRT2 );
		pRenderContext->SetGBufferTexNormal( m_GBufNormal2 );
		pRenderContext->SetGBufferTexLightRim( m_GBufWarp2 );
		pRenderContext->SetGBufferShadowMap( m_ShadowMap );
		if ( !m_bUnknown40c )
			return;

		if ( view.width != m_GBufDepthRT2->GetActualWidth() || view.height != m_GBufDepthRT2->GetActualHeight() )
		{
			DevMsg( "ERROR!! - Secondary View NewLights RT SIZE MISMATCH VIEWSIZE - %d : %d : %d GBUFFER SIZE - %d : %d \n", view.width, view.height, nPass, m_GBufDepthRT2->GetActualWidth(), m_GBufDepthRT2->GetActualHeight() );
			pRenderContext->SetGBufferMode( (GPU_GBUFFER_MODES_TYPE_T)2 );
			pRenderContext->SetGBufferState( g_NewRenderer.m_GBufferState );
			g_CascadeLightManager.DisableCSM( false );
			return;
		}

		s_StatsSecondary.Start();
		pRenderContext->PushRenderTargetAndViewport( m_GBufLightDiff2, m_GBufDepth2, 0, 0, view.width, view.height );
		pRenderContext->SetRenderTargetEx( 1, m_GBufLightSpec2 );
		pRenderContext->SetRenderTargetEx( 2, m_GBufLightRim2 );
	}

	pRenderContext->ClearColor4ub( 0, 0, 0, 0 );
	pRenderContext->ClearBuffers( true, false, false );
	pRenderContext->SetStencilEnable( false );
	DrawPointLights( view, pRenderContext );
	DrawSpotLights( view, pRenderContext );
	pRenderContext->ClearBuffers( false, false, false );
	pRenderContext->SetStencilEnable( false );
	pRenderContext->CullMode( MATERIAL_CULLMODE_CCW );
	pRenderContext->SetRenderTargetEx( 1, NULL );
	pRenderContext->SetRenderTargetEx( 2, NULL );
	pRenderContext->PopRenderTargetAndViewport();

	if ( bMainView )
	{
		pRenderContext->SetGBufferTexDepth( m_GBufDepthRT );
		pRenderContext->SetGBufferTexLightDiff( m_GBufLightDiff );
		pRenderContext->SetGBufferTexLightSpec( m_GBufLightSpec );
		pRenderContext->SetGBufferTexLightRim( m_GBufLightRim );
		pRenderContext->SetGBufferTexLightDiffNeg( m_GBufLightDiff );
	}
	else
	{
		pRenderContext->SetGBufferTexDepth( m_GBufDepthRT2 );
		pRenderContext->SetGBufferTexLightDiff( m_GBufLightDiff2 );
		pRenderContext->SetGBufferTexLightSpec( m_GBufLightSpec2 );
		pRenderContext->SetGBufferTexLightRim( m_GBufLightRim2 );
		pRenderContext->SetGBufferTexLightDiffNeg( m_GBufLightDiff2 );
		view.m_flAspectRatio = flAspectRatio;
	}
	pRenderContext->CullMode( MATERIAL_CULLMODE_CCW );

	if ( bMainView )
	{
		s_Stats.End();
		if ( nr_fps_spam.GetInt() > 0 )
			s_Stats.Print();
	}
	else
	{
		s_StatsSecondary.End();
		if ( nr_fps_spam.GetInt() > 0 )
			s_StatsSecondary.Print();
	}
}

void CNewRenderer::RenderShadowFace( newLightShadowFace_t *pFace, bool bStatic, bool bFlag5, bool bClear, bool bFlags01, bool bFlag2 )
{
	if ( nr_debug_shadow_render_internal_disable.GetBool() || pFace->m_nIndex < 0 )
		return;

	CMatRenderContextPtr pRenderContext( materials );

	Vector4D vecRect( 0.0f, 0.0f, 0.0f, 0.0f );
	Vector4D vecTexRect( 0.0f, 0.0f, 0.0f, 0.0f );
	switch ( pFace->m_nShadowRes )
	{
	case NEWLIGHT_SHADOWRES_HIGH:
		vecRect = m_ShadowSlotRects[0][pFace->m_nIndex];
		vecTexRect = vecRect + m_vecShadowTexelOffset[2];
		break;
	case NEWLIGHT_SHADOWRES_MEDIUM:
		vecRect = m_ShadowSlotRects[1][pFace->m_nIndex];
		vecTexRect = m_ShadowSlotRects[1][pFace->m_nIndex] + m_vecShadowTexelOffset[1];
		break;
	case NEWLIGHT_SHADOWRES_LOW:
		vecRect = m_ShadowSlotRects[2][pFace->m_nIndex];
		vecTexRect = m_ShadowSlotRects[2][pFace->m_nIndex] + m_vecShadowTexelOffset[0];
		break;
	}
	pFace->m_vecUnknown4c = vecTexRect;

	float flSpan = vecRect.z - vecRect.x;
	CViewSetup shadowView;
	shadowView.x = vecRect.x * m_nShadowAtlasWidth;
	shadowView.y = vecRect.y * m_nShadowAtlasHeight;
	shadowView.width = flSpan * m_nShadowAtlasWidth;
	shadowView.height = flSpan * m_nShadowAtlasHeight;
	shadowView.m_flAspectRatio = 1.0f;
	shadowView.m_bRenderToSubrectOfLargerScreen = true;
	shadowView.origin = pFace->m_vecOrigin;
	shadowView.angles = pFace->m_angAngles;
	shadowView.fov = nr_shadow_fov_overrite.GetFloat() < 0.0f ? pFace->m_flParams[6] : nr_shadow_fov_overrite.GetFloat();
	shadowView.zNear = nr_shadow_nearz_overrite.GetFloat() < 0.0f ? pFace->m_flParams[4] : nr_shadow_nearz_overrite.GetFloat();
	shadowView.zFar = nr_shadow_farz_overrite.GetFloat() < 0.0f ? pFace->m_flParams[5] : nr_shadow_farz_overrite.GetFloat();
	if ( nr_shadow_farz_limit.GetFloat() > shadowView.zNear )
		shadowView.zFar = Min( shadowView.zFar, nr_shadow_farz_limit.GetFloat() );
	VMatrix matView, matProj, matViewProj;
	shadowView.m_bDoBloomAndToneMapping = false;
	MatrixSetIdentity( matView );
	MatrixSetIdentity( matProj );
	MatrixSetIdentity( matViewProj );
	shadowView.ComputeViewMatrices( &matView, &matProj, &matViewProj );
	pFace->m_matShadow = matViewProj;

	float flDepthBias = pFace->m_flParams[1];
	float flSlopeBias = pFace->m_flParams[2];
	if ( nr_shadow_biasoverwrite_generic.GetBool() )
	{
		flDepthBias = nr_shadow_biasdepth.GetFloat();
		flSlopeBias = nr_shadow_biasslope.GetFloat();
	}

	bool bFlag0 = bFlags01 && pFace->m_bFlags[0];
	bool bFlag1 = m_bUnknownd8b64 && bFlags01 && pFace->m_bFlags[1];
	bool bFlag2Face = m_bUnknownd8b65 && bFlag2 && pFace->m_bFlags[2];
	bool bFlag4 = pFace->m_bFlags[3];

	if ( bClear )
	{
		m_GBufferState.m_Light.m_vecLightShadowRect[0] = vecRect;
		pRenderContext->SetGBufferState( m_GBufferState );
		pRenderContext->SetGBufferTexDepth( m_ShadowMapStaticRT );
		pRenderContext->PushRenderTargetAndViewport( m_ShadowMapRT, m_ShadowMap, shadowView.x, shadowView.y, shadowView.width, shadowView.height );
		pRenderContext->ClearColor4ub( 255, 255, 255, 255 );
		pRenderContext->ClearBuffers( true, true, true );
		pRenderContext->CullMode( MATERIAL_CULLMODE_NONE );
		pRenderContext->Bind( m_pDepthCopyMaterial );
		m_pLightMesh2->Draw();
		pRenderContext->PopRenderTargetAndViewport();
		pRenderContext->CullMode( MATERIAL_CULLMODE_CCW );
	}

	pRenderContext->SetShadowDepthBiasFactors( flSlopeBias, flDepthBias );
	if ( bStatic )
		view->UpdateDeferredShadowDepthTexture( m_ShadowMapStaticRT, m_ShadowMap, shadowView, bFlag0, bFlag1, bFlag2Face, false, bFlag4, bFlag5, true, false );
	else
		view->UpdateDeferredShadowDepthTexture( m_ShadowMapRT, m_ShadowMap, shadowView, bFlag0, bFlag1, bFlag2Face, false, bFlag4, bFlag5, false, true );
	pRenderContext->Flush( true );
}

void CNewRenderer::RenderShadows( const CViewSetup &view )
{
	int nPasses;
	CMatRenderContextPtr pRenderContext( materials );
	static int s_nFrames;

	if ( !m_bUnknown408 )
	{
		s_nFrames++;
	}
	else
	{
		m_bUnknown408 = false;
		pRenderContext->PushRenderTargetAndViewport( m_ShadowMapRT, m_ShadowMap, 0, 0, m_nShadowAtlasWidth, m_nShadowAtlasHeight );
		pRenderContext->ClearColor4ub( 255, 255, 255, 255 );
		pRenderContext->ClearBuffers( true, true );
		pRenderContext->PopRenderTargetAndViewport();
		pRenderContext->PushRenderTargetAndViewport( m_ShadowMapStaticRT, NULL, 0, 0, m_nShadowAtlasWidth, m_nShadowAtlasHeight );
		pRenderContext->ClearColor4ub( 255, 255, 255, 255 );
		pRenderContext->ClearBuffers( true, true );
		pRenderContext->PopRenderTargetAndViewport();
		pRenderContext->PushRenderTargetAndViewport( m_ShadowMapFlashlightRT, m_ShadowMapFlashlight, 0, 0, m_nShadowAtlasWidth, m_nShadowAtlasHeight );
		pRenderContext->ClearColor4ub( 255, 255, 255, 255 );
		pRenderContext->ClearBuffers( true, true );
		pRenderContext->PopRenderTargetAndViewport();
		s_nFrames = 1;
	}

	if ( s_nFrames <= 3 )
	{
		m_ShadowUpdateQueue.RemoveAll();
		return;
	}
	if ( g_CascadeLightManager.GetUnknown992e() )
	{
		m_ShadowUpdateQueue.RemoveAll();
		return;
	}
	VPROF_BUDGET( "CViewRender::RenderShadows", "DEFERRED_SHADOWS" );
	static ConVarRef r_gbuffer_disable( "r_gbuffer_disable" );
	if ( r_gbuffer_disable.GetInt() || !m_bShadowRenderTargetsReady || nr_shadow_quality.GetInt() <= 0 )
	{
		m_ShadowUpdateQueue.RemoveAll();
		return;
	}
	{
			static ConVarRef nr_fps_spam( "nr_fps_spam" );
			static NRPerfStats_t s_Stats( "ShadowPass" );
			s_Stats.Start();

			nPasses = nr_shadow_max_passes_per_frame.GetInt();
			int nMaxPasses = Clamp( nPasses, 1, 50 );
			nMaxPasses = MIN( nMaxPasses, m_ShadowUpdateQueue.Count() );
			if ( nMaxPasses > 0 )
			{
				for ( int i = 0; i < nMaxPasses; i++ )
				{
					newLightShadowFace_t *pFace = m_ShadowUpdateQueue[i];
					RenderShadowFace( pFace, pFace->m_bState[0], pFace->m_bState[1], pFace->m_bState[2], pFace->m_bState[3], pFace->m_bState[4] );

					pFace = m_ShadowUpdateQueue[i];
					pFace->m_bNeedsUpdate = false;
					pFace->m_nUpdateCount = 0;
					if ( !pFace->m_bRendered )
					{
						if ( pFace->m_nShadowType == NEWLIGHT_SHADOW_STATIONARY )
						{
							pFace->m_bState[0] = false;
							pFace->m_bState[1] = false;
							pFace->m_bState[2] = true;
							pFace->m_bState[3] = false;
							pFace->m_bState[4] = true;
						}
						if ( pFace->m_nShadowType == NEWLIGHT_SHADOW_STATIC )
						{
							pFace->m_bState[0] = false;
							pFace->m_bState[1] = false;
							pFace->m_bState[2] = false;
							pFace->m_bState[3] = false;
							pFace->m_bState[4] = false;
						}
						pFace->m_bRendered = true;
					}
				}
#ifdef OSX
				// UpdatePerFrame copied each face's shadow projection and atlas rect into the light's shader data before this
				// loop recomputed them for the faces it rendered, so a moving light (the Blue Shift tram's headlights) read this
				// frame's shadow map through last frame's projection. The depth bias hides that one-frame offset while the
				// light moves evenly; when its interpolated step jumps (every 15 frames at 60 fps on the tram) lit surfaces are
				// judged shadowed and go dark for that frame. Copy the projections the shadow maps were just rendered with.
				for ( int i = 0; i < m_PointLights.Count(); i++ )
				{
					for ( int j = 0; j < 6; j++ )
					{
						m_PointLights[i]->m_ShaderData.m_matShadow[j] = m_PointLights[i]->m_Faces[j].m_matShadow;
						m_PointLights[i]->m_ShaderData.m_vecShadowRect[j] = m_PointLights[i]->m_Faces[j].m_vecUnknown4c;
					}
				}
				for ( int i = 0; i < m_PointLightList0.Count(); i++ )
				{
					for ( int j = 0; j < 6; j++ )
					{
						m_PointLightList0[i]->m_ShaderData.m_matShadow[j] = m_PointLightList0[i]->m_Faces[j].m_matShadow;
						m_PointLightList0[i]->m_ShaderData.m_vecShadowRect[j] = m_PointLightList0[i]->m_Faces[j].m_vecUnknown4c;
					}
				}
				for ( int i = 0; i < m_SpotLights.Count(); i++ )
				{
					m_SpotLights[i]->m_ShaderData.m_matShadow[0] = m_SpotLights[i]->m_Face.m_matShadow;
					m_SpotLights[i]->m_ShaderData.m_vecShadowRect[0] = m_SpotLights[i]->m_Face.m_vecUnknown4c;
				}
				for ( int i = 0; i < m_SpotLightList0.Count(); i++ )
				{
					m_SpotLightList0[i]->m_ShaderData.m_matShadow[0] = m_SpotLightList0[i]->m_Face.m_matShadow;
					m_SpotLightList0[i]->m_ShaderData.m_vecShadowRect[0] = m_SpotLightList0[i]->m_Face.m_vecUnknown4c;
				}
#endif
#line 4556
			}
			m_ShadowUpdateQueue.RemoveAll();

			if ( gb_point_debug_enabled.GetBool() && gb_point_shadow_debug_enabled.GetBool() )
			{
				for ( int i = 0; i < 6; i++ )
					RenderShadowFace( &m_PointLight47c.m_Faces[i], false, true, false, true, true );
			}
			if ( gb_spot_debug_enabled.GetBool() && gb_spot_shadow_debug_enabled.GetBool() )
				RenderShadowFace( &m_SpotLightbf8.m_Face, false, true, false, true, true );
			if ( m_SpotLight1068.m_bActive || gb_flashlight_enabled.GetBool() )
				RenderFlashlightShadowMap();

			s_Stats.End();
			if ( nr_fps_spam.GetInt() > 0 )
				DevMsg( " %s - ms : %g  Avg: %g \n", s_Stats.m_szName, s_Stats.m_flLast, s_Stats.m_flAvg );
	}
}

static void gb_point_spawn100( const CCommand &args )
{
	static Vector s_vecXfireOrigin( 254.55106f, -45.205376f, 43.498455f );
	static QAngle s_angXfire( 0.0f, 170.66801f, 0.0f );

	if ( s_bSpawnedLights )
	{
		Msg( "You forgot to remove prev 100 lights..... Removing....\n" );
		gb_point_spawn100_remove( args );
	}

	C_BasePlayer *pPlayer = C_BasePlayer::GetLocalPlayer();
	Vector vecOrigin = pPlayer->GetAbsOrigin();
	QAngle angles = pPlayer->GetAbsAngles();
	if ( gb_point_spawn100_mode_xfire.GetBool() )
	{
		vecOrigin = s_vecXfireOrigin;
		angles = s_angXfire;
	}

	VMatrix mat = SetupMatrixAngles( angles );
	Vector vecForward = mat.GetForward().Normalized();
	Vector vecRight = -mat.GetLeft().Normalized();

	int nIdx = 0;
	for ( int i = 0; i < 10; i++ )
	{
		for ( int j = 0; j < 10; j++, nIdx++ )
		{
			s_pSpawnedLights[nIdx] = NULL;
			s_pSpawnedLights[nIdx] = g_NewRenderer.CreateCodePointLight( 0 );
			if ( !s_pSpawnedLights[nIdx] )
				continue;

			s_pSpawnedLights[nIdx]->m_bActive = true;
			s_pSpawnedLights[nIdx]->m_vecOrigin = vecOrigin + vecForward * 100.0f * i + vecRight * 100.0f * j;
			s_pSpawnedLights[nIdx]->m_flRange = random->RandomFloat( 100.0f, 500.0f );
			s_pSpawnedLights[nIdx]->m_vecColor = Vector( random->RandomFloat( 0.0f, 1.0f ), random->RandomFloat( 0.0f, 1.0f ), random->RandomFloat( 0.0f, 1.0f ) );
			s_pSpawnedLights[nIdx]->m_flMaxDist = random->RandomFloat( 200.0f, 6000.0f );
			s_pSpawnedLights[nIdx]->m_nUnknown34[1] = 2;
			s_pSpawnedLights[nIdx]->m_bHasCookie = false;
			s_pSpawnedLights[nIdx]->m_vecUnknown498 = Vector( -s_pSpawnedLights[nIdx]->m_flRange, -s_pSpawnedLights[nIdx]->m_flRange, -s_pSpawnedLights[nIdx]->m_flRange ) + s_pSpawnedLights[nIdx]->m_vecOrigin;
			s_pSpawnedLights[nIdx]->m_vecUnknown4a4 = s_pSpawnedLights[nIdx]->m_vecOrigin + Vector( s_pSpawnedLights[nIdx]->m_flRange, s_pSpawnedLights[nIdx]->m_flRange, s_pSpawnedLights[nIdx]->m_flRange );

			if ( nIdx < 1 )
			{
				for ( int f = 0; f < 6; f++ )
				{
					s_pSpawnedLights[nIdx]->m_bFaceEnabled[f] = true;
					s_pSpawnedLights[nIdx]->m_Faces[f].m_nShadowType = NEWLIGHT_SHADOW_DYNAMIC;
					s_pSpawnedLights[nIdx]->m_Faces[f].m_nShadowRes = NEWLIGHT_SHADOWRES_HIGH;
					s_pSpawnedLights[nIdx]->m_Faces[f].m_flParams[1] = nr_shadow_biasdepth.GetFloat();
					s_pSpawnedLights[nIdx]->m_Faces[f].m_flParams[2] = nr_shadow_biasslope.GetFloat();
					s_pSpawnedLights[nIdx]->m_Faces[f].m_flParams[4] = 1.0f;
					s_pSpawnedLights[nIdx]->m_Faces[f].m_flParams[5] = s_pSpawnedLights[nIdx]->m_flRange;
					s_pSpawnedLights[nIdx]->m_Faces[f].m_flParams[6] = 90.0f;
					s_pSpawnedLights[nIdx]->m_Faces[f].m_vecOrigin = s_pSpawnedLights[nIdx]->m_vecOrigin;
				}
			}
			else if ( nIdx < 14 )
			{
				for ( int f = 0; f < 6; f++ )
				{
					s_pSpawnedLights[nIdx]->m_bFaceEnabled[f] = true;
					s_pSpawnedLights[nIdx]->m_Faces[f].m_nShadowType = NEWLIGHT_SHADOW_DYNAMIC;
					s_pSpawnedLights[nIdx]->m_Faces[f].m_nShadowRes = NEWLIGHT_SHADOWRES_MEDIUM;
					s_pSpawnedLights[nIdx]->m_Faces[f].m_flParams[1] = nr_shadow_biasdepth.GetFloat();
					s_pSpawnedLights[nIdx]->m_Faces[f].m_flParams[2] = nr_shadow_biasslope.GetFloat();
					s_pSpawnedLights[nIdx]->m_Faces[f].m_flParams[4] = 1.0f;
					s_pSpawnedLights[nIdx]->m_Faces[f].m_flParams[5] = s_pSpawnedLights[nIdx]->m_flRange;
					s_pSpawnedLights[nIdx]->m_Faces[f].m_flParams[6] = 90.0f;
					s_pSpawnedLights[nIdx]->m_Faces[f].m_vecOrigin = s_pSpawnedLights[nIdx]->m_vecOrigin;
				}
			}
			else if ( nIdx < 21 )
			{
				for ( int f = 0; f < 6; f++ )
				{
					s_pSpawnedLights[nIdx]->m_bFaceEnabled[f] = true;
					s_pSpawnedLights[nIdx]->m_Faces[f].m_nShadowType = NEWLIGHT_SHADOW_DYNAMIC;
					s_pSpawnedLights[nIdx]->m_Faces[f].m_nShadowRes = NEWLIGHT_SHADOWRES_LOW;
					s_pSpawnedLights[nIdx]->m_Faces[f].m_flParams[1] = nr_shadow_biasdepth.GetFloat();
					s_pSpawnedLights[nIdx]->m_Faces[f].m_flParams[2] = nr_shadow_biasslope.GetFloat();
					s_pSpawnedLights[nIdx]->m_Faces[f].m_flParams[4] = 1.0f;
					s_pSpawnedLights[nIdx]->m_Faces[f].m_flParams[5] = s_pSpawnedLights[nIdx]->m_flRange;
					s_pSpawnedLights[nIdx]->m_Faces[f].m_flParams[6] = 90.0f;
					s_pSpawnedLights[nIdx]->m_Faces[f].m_vecOrigin = s_pSpawnedLights[nIdx]->m_vecOrigin;
				}
			}

			g_NewRenderer.AddCodeLight( s_pSpawnedLights[nIdx] );
		}
	}
	s_bSpawnedLights = true;
}

static void gb_point_spawn1002( const CCommand &args )
{
	static Vector s_vecXfireOrigin( 254.55106f, -45.205376f, 43.498455f );
	static QAngle s_angXfire( 0.0f, 170.66801f, 0.0f );

	if ( s_bSpawnedLights2 )
	{
		Msg( "You forgot to remove prev 100 lights..... Removing....\n" );
		gb_point_spawn100_remove2( args );
	}

	C_BasePlayer *pPlayer = C_BasePlayer::GetLocalPlayer();
	Vector vecOrigin = pPlayer->GetAbsOrigin();
	QAngle angles = pPlayer->GetAbsAngles();
	if ( gb_point_spawn100_mode_xfire.GetBool() )
	{
		vecOrigin = s_vecXfireOrigin;
		angles = s_angXfire;
	}

	VMatrix mat = SetupMatrixAngles( angles );
	Vector vecForward = mat.GetForward().Normalized();
	Vector vecRight = -mat.GetLeft().Normalized();

	int nIdx = 0;
	for ( int i = 0; i < 10; i++ )
	{
		for ( int j = 0; j < 10; j++, nIdx++ )
		{
			s_pSpawnedLights2[nIdx] = NULL;
			s_pSpawnedLights2[nIdx] = g_NewRenderer.CreateCodePointLight( 0 );
			if ( !s_pSpawnedLights[nIdx] )
				continue;

			s_pSpawnedLights2[nIdx]->m_bActive = true;
			s_pSpawnedLights2[nIdx]->m_vecOrigin = vecOrigin + vecForward * 100.0f * i + vecRight * 100.0f * j;
			s_pSpawnedLights2[nIdx]->m_flRange = random->RandomFloat( 400.0f, 800.0f );
			s_pSpawnedLights2[nIdx]->m_vecColor = Vector( random->RandomFloat( 0.0f, 1.0f ), random->RandomFloat( 0.0f, 1.0f ), random->RandomFloat( 0.0f, 1.0f ) );
			s_pSpawnedLights2[nIdx]->m_flMaxDist = random->RandomFloat( 200.0f, 8000.0f );
			s_pSpawnedLights2[nIdx]->m_nUnknown34[1] = 2;
			s_pSpawnedLights2[nIdx]->m_bHasCookie = false;
			s_pSpawnedLights2[nIdx]->m_vecUnknown498 = s_pSpawnedLights2[nIdx]->m_vecOrigin + Vector( -s_pSpawnedLights2[nIdx]->m_flRange, -s_pSpawnedLights2[nIdx]->m_flRange, -s_pSpawnedLights2[nIdx]->m_flRange );
			s_pSpawnedLights2[nIdx]->m_vecUnknown4a4 = s_pSpawnedLights2[nIdx]->m_vecOrigin + Vector( s_pSpawnedLights2[nIdx]->m_flRange, s_pSpawnedLights2[nIdx]->m_flRange, s_pSpawnedLights2[nIdx]->m_flRange );
			g_NewRenderer.AddCodeLight( s_pSpawnedLights2[nIdx] );
		}
	}
	s_bSpawnedLights2 = true;
}
