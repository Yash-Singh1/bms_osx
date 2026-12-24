//========= Copyright Crowbar Collective, All rights reserved. ============//
//
// Purpose: Black Mesa's screen-space post processing (god rays, xog fog).
//
//=============================================================================//

#include "cbase.h"
#include "newpostprocess.h"
#include "newrenderer.h"
#include "c_newlights.h"
#include "c_newxog.h"
#include "view_shared.h"
#include "iviewrender.h"
#include "viewrender.h"
#include "gamerules.h"
#include "c_bms_player.h"
#include "bms_weapon_base.h"
#include "c_lensflare.h"
#include "materialsystem/imaterialsystem.h"
#include "materialsystem/imaterial.h"
#include "materialsystem/imesh.h"
#include "materialsystem/itexture.h"
#include "tier0/vprof.h"
#include "tier2/tier2.h"

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

ConVar np_active( "np_active", "1", FCVAR_HIDDEN );
ConVar np_quality( "np_quality", "1", 0, "0: OFF 1: ON" );
ConVar np_gr_quality( "np_gr_quality", "2", FCVAR_ARCHIVE, "0: OFF 1: SunOlny 2: SunAndLocalLights", true, 0.0f, true, 2.0f );
ConVar np_gr_quality_sample_count( "np_gr_quality_sample_count", "3", FCVAR_ARCHIVE, "0: 8 1: 16 2: 32 3: 64 4: 128", true, 0.0f, true, 4.0f );
ConVar np_gr_quality_pass_count( "np_gr_quality_pass_count", "1", FCVAR_ARCHIVE, "1-4", true, 1.0f, true, 4.0f );
ConVar np_gr_override( "np_gr_override", "0", 0 );
ConVar np_gr_override_angles( "np_gr_override_angles", "0", 0 );
ConVar np_gr_angles( "np_gr_angles", "55 75 0", 0 );
ConVar np_gr_pushbackdistance( "np_gr_pushbackdistance", "5000", 0 );
ConVar np_gr_density( "np_gr_density", "1.0", 0, "Controls the length of rays/volumetric shadows. 1.0 should work in 99% cases. Good value range is 0.5 to 1.5" );
ConVar np_gr_weight( "np_gr_weight", "1.0", 0, "Controls the intensity of volumetric shadow. Blocking of rays by geometry. good values 0.1 - 10.0" );
ConVar np_gr_decay( "np_gr_decay", "1.0", FCVAR_HIDDEN, "NOT being used" );
ConVar np_gr_exposure( "np_gr_exposure", "2.0", 0, "Controls the intensity of Rays during blending pass with main scene 2.0 is a good start. Good values are 1.0 - 10.0" );
ConVar np_gr_distfactor( "np_gr_distfactor", "1.0", 0, "Controls the falloff of rays / length. 1.0f is a good starting value increase or decrease in the increments of 0.1. 0.0 will make the rays dissappear only disk will be rendererd." );
ConVar np_gr_radius( "np_gr_radius", "0.02", 0, "Radius of Disk/circle of sun in texturespace. 1.0 will be full screen 0.5 is half screen etc" );
ConVar np_gr_inner( "np_gr_inner", "0.8", 0, "Used to control the thickness of circumference. % of radius used as inner circle radius. ( np_gr_radius * np_gr_inner = inner circle radius ). " );
ConVar np_gr_col_inner( "np_gr_col_inner", "128 200 255 255", 0 );
ConVar np_gr_col_outer( "np_gr_col_outer", "255 255 164 255", 0 );
ConVar np_gr_col_rays( "np_gr_col_rays", "200 200 255 255", 0 );
ConVar np_FPS_Indicator_enabled( "np_FPS_Indicator_enabled", "0", 0 );
ConVar np_xog_pass_before_godrays( "np_xog_pass_before_godrays", "1", 0 );
ConVar np_xog_debug_rt_on( "np_xog_debug_rt_on", "0", 0 );
ConVar np_xog_vol_check_threshold( "np_xog_vol_check_threshold", "10", 0 );
static ConVar np_xog_debug_vol_force_inside( "np_xog_debug_vol_force_inside", "0", 0 );
ConVar np_xbowscope_quality( "np_xbowscope_quality", "2", 0, "(0-2)", true, 0.0f, true, 2.0f );
ConVar np_xbowscope_size( "np_xbowscope_size", "1.0", 0, "(0-1)" );
ConVar np_xbowscope_offset( "np_xbowscope_offset", "0.0 0.0", 0, "offset from center in screen space" );

CNewPostProcess g_NewPostProcess;

static void np_xog_debug_show_all( const CCommand &args );
static ConCommand np_xog_debug_show_all_command( "np_xog_debug_show_all", np_xog_debug_show_all, "", FCVAR_CHEAT );

bool CNewPostProcess::Init()
{
	Msg( "CNewPostProcess::Init\n" );
	return true;
}

void CNewPostProcess::PostInit()
{
	Msg( "CNewPostProcess::PostInit\n" );
}

void CNewPostProcess::LevelInitPreEntity()
{
	Msg( "CNewPostProcess::LevelInitPreEntity\n" );

	CMatRenderContextPtr pRenderContext( materials );
	if ( pRenderContext )
	{
		ResetLevelState();
		InitEverything();
		m_bUnknown331 = true;
		materials->ReEnableRenderTargetAllocation_IRealizeIfICallThisAllTexturesWillBeUnloadedAndLoadTimeWillSufferHorribly();
		materials->BeginRenderTargetAllocation();
		InitializeCustomRenderTargets( materials );
		materials->EndRenderTargetAllocation();
		materials->FinishRenderTargetAllocation();
		m_bUnknown32c = true;
	}
	else
	{
		m_bActive = false;
	}
}

void CNewPostProcess::LevelInitPostEntity()
{
	Msg( "CNewPostProcess::LevelInitPostEntity\n" );
}

void CNewPostProcess::LevelShutdownPreEntity()
{
	Msg( "CNewPostProcess::LevelShutdownPreEntity\n" );
}

void CNewPostProcess::LevelShutdownPostEntity()
{
	Msg( "CNewPostProcess::LevelShutdownPostEntity\n" );
	ShutdownCustomRenderTargets();

	CMatRenderContextPtr pRenderContext( materials );
	if ( pRenderContext )
	{
		pRenderContext->DestroyStaticMesh( m_pMeshes49c[0] );
		pRenderContext->DestroyStaticMesh( m_pMeshes49c[1] );
		pRenderContext->DestroyStaticMesh( m_pMeshes49c[2] );
		pRenderContext->DestroyStaticMesh( m_pMeshes49c[3] );
		pRenderContext->DestroyStaticMesh( m_pMesh6d8 );
		m_pMeshes49c[0] = NULL;
		m_pMeshes49c[1] = NULL;
		m_pMeshes49c[2] = NULL;
		m_pMeshes49c[3] = NULL;
		m_pMesh6d8 = NULL;
		m_bUnknown32e = false;
		m_bUnknown331 = false;
		m_bUnknown32c = false;
	}
	m_bUnknown32c = false;
	m_bUnknown32d = false;
	m_bUnknown32e = false;
	m_bUnknown330 = false;
	m_bActive = false;
	m_bUnknown331 = false;
	m_flUnknown334 = 1.0f;
	m_flUnknown338 = 1.0f;
	m_pXogGlobal = NULL;
	m_pXogSkyOnly = NULL;
}

void CNewPostProcess::DrawLensflares( const CViewSetup &view )
{
	for ( int i = 0; i < m_Lensflares.Count(); i++ )
	{
		m_Lensflares[i]->DrawLensflare( 0 );
	}
}

void CNewPostProcess::Shutdown()
{
	Msg( "CNewPostProcess::Shutdown\n" );
}

static void np_xog_debug_show_all( const CCommand &args )
{
	Msg( "\n\n >>>>>>>>>>>>>>>>>>>>>>>> LIST OF ALL XOG ENTITIES :: Count - %d <<<<<<<<<<<<<<<<<<<<<<<<<<<< \n\n", g_NewPostProcess.m_XogVolumes.Count() + 2 );

	if ( g_NewPostProcess.m_pXogGlobal )
		Msg( " 0 XogName - %s Enabled - %d \n", g_NewPostProcess.m_pXogGlobal->xogName, g_NewPostProcess.m_pXogGlobal->m_bEnabled );
	else
		Msg( " 0 XogName - NULL \n" );

	if ( g_NewPostProcess.m_pXogSkyOnly )
		Msg( " 1 XogName - %s Enabled - %d \n", g_NewPostProcess.m_pXogSkyOnly->xogName, g_NewPostProcess.m_pXogSkyOnly->m_bEnabled );
	else
		Msg( " 1 XogName - NULL \n" );

	for ( int i = 0; i < g_NewPostProcess.m_XogVolumes.Count(); i++ )
	{
		C_NewXogVolume *pXog = g_NewPostProcess.m_XogVolumes[i];
		Msg( " %d) XogName - %s Enabled - %d \n", i + 2, pXog->xogName, pXog->m_bEnabled );
	}

	Msg( "\n >>>>>>>>>>>>>>>>>>>>>>>> Select Desired XogEntity with np_xog_override for Editing <<<<<<<<<<<<<<<<<<<<<<<<<<<< \n\n" );
}

static int XogVolumeSortFunc( C_NewXogVolume * const *ppLeft, C_NewXogVolume * const *ppRight )
{
#ifdef _MSC_VER
	Vector vecLeftPos = ( *ppLeft )->GetAbsOrigin();
	float flLeft = g_NewPostProcess.m_vecUnknown714.DistToSqr( vecLeftPos );
	Vector vecRightPos = ( *ppRight )->GetAbsOrigin();
	float flRight = g_NewPostProcess.m_vecUnknown714.DistToSqr( vecRightPos );
#else
	Vector vecLeft = g_NewPostProcess.m_vecUnknown714 - ( *ppLeft )->GetAbsOrigin();
	float flLeft = vecLeft.y * vecLeft.y + vecLeft.z * vecLeft.z + vecLeft.x * vecLeft.x;
	Vector vecRight = g_NewPostProcess.m_vecUnknown714 - ( *ppRight )->GetAbsOrigin();
	float flRight = DotProduct( vecRight, vecRight );
#endif
	return ( flLeft > flRight ) ? 1 : -1;
}

CNewPostProcess::~CNewPostProcess()
{
}

void CNewPostProcess::ResetLevelState()
{
	m_bUnknown32c = false;
	m_bUnknown32d = false;
	m_bUnknown32e = false;
	m_bActive = np_active.GetInt() > 0;
	m_bUnknown330 = false;
	m_bUnknown331 = false;
	m_pGRMaskMaterials[0] = NULL;
	m_pGRBlurMaterials[0] = NULL;
	for ( int i = 0; i < 4; i++ )
	{
		m_pGRFinalMaterials[i] = NULL;
	}
	m_pGRDiskMaterial = NULL;
	m_pMaterial480 = NULL;
	m_pMaterial484 = NULL;
	m_pMaterial488 = NULL;
	m_pMeshes49c[0] = NULL;
	m_pMeshes49c[1] = NULL;
	m_pMeshes49c[2] = NULL;
	m_pMeshes49c[3] = NULL;
	m_pMesh6d8 = NULL;
	m_flUnknown334 = 1.0f;
	m_flUnknown338 = 1.0f;
	for ( int i = 0; i < 2; i++ )
	{
		for ( int j = 0; j < 5; j++ )
		{
			m_pMaterials6b0[i][j] = NULL;
		}
	}
	m_pMaterials704[0] = NULL;
	m_pMaterials704[1] = NULL;
	m_pMaterials704[2] = NULL;
	m_pMaterials704[3] = NULL;
	m_nUnknown6e0[0] = ( 4 - np_xbowscope_quality.GetInt() > 0 ) ? (int)powf( 2.0f, (float)( 4 - np_xbowscope_quality.GetInt() ) ) : 1;
	m_nUnknown6e0[1] = 0;
	m_nUnknown6e0[2] = 0;
	m_pXogGlobal = NULL;
	m_pXogSkyOnly = NULL;
}

void CNewPostProcess::ResetState()
{
	m_bUnknown32c = false;
	m_bUnknown32d = false;
	m_bUnknown32e = false;
	m_bUnknown330 = false;
	m_bActive = false;
	m_bUnknown331 = false;
	m_flUnknown334 = 1.0f;
	m_flUnknown338 = 1.0f;
	m_pXogGlobal = NULL;
	m_pXogSkyOnly = NULL;
}

bool CNewPostProcess::InitEverything()
{
	Msg( "CNewPostProcess::InitEVerything\n" );

	CMatRenderContextPtr pRenderContext( materials );
	if ( m_bActive && pRenderContext )
	{
		if ( !m_pMeshes49c[0] )
		{
			CMeshBuilder meshBuilder;
			m_pMeshes49c[0] = pRenderContext->CreateStaticMesh( VERTEX_POSITION | VERTEX_TEXCOORD_SIZE( 0, 2 ), TEXTURE_GROUP_RENDER_TARGET );
			meshBuilder.Begin( m_pMeshes49c[0], MATERIAL_QUADS, 1 );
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

			if ( !m_pMeshes49c[1] )
			{
				m_pMeshes49c[1] = pRenderContext->CreateStaticMesh( VERTEX_POSITION | VERTEX_TEXCOORD_SIZE( 0, 2 ), TEXTURE_GROUP_RENDER_TARGET );
				meshBuilder.Begin( m_pMeshes49c[1], MATERIAL_QUADS, 1 );
				meshBuilder.SetCompressionType( VERTEX_COMPRESSION_NONE );

				meshBuilder.Position3f( 0.0f, 1.0f, -1.0f );
				meshBuilder.TexCoord2f( 0, 0.0f, 1.0f );
				meshBuilder.AdvanceVertex();
				meshBuilder.Position3f( 0.0f, 1.0f, 1.0f );
				meshBuilder.TexCoord2f( 0, 0.0f, 0.0f );
				meshBuilder.AdvanceVertex();
				meshBuilder.Position3f( 0.0f, -1.0f, 1.0f );
				meshBuilder.TexCoord2f( 0, 1.0f, 0.0f );
				meshBuilder.AdvanceVertex();
				meshBuilder.Position3f( 0.0f, -1.0f, -1.0f );
				meshBuilder.TexCoord2f( 0, 1.0f, 1.0f );
				meshBuilder.AdvanceVertex();

				meshBuilder.End();
			}

			if ( !m_pMeshes49c[2] )
			{
				m_pMeshes49c[2] = pRenderContext->CreateStaticMesh( VERTEX_POSITION | VERTEX_TEXCOORD_SIZE( 0, 2 ), TEXTURE_GROUP_RENDER_TARGET );
				meshBuilder.Begin( m_pMeshes49c[2], MATERIAL_QUADS, 6 );
				meshBuilder.SetCompressionType( VERTEX_COMPRESSION_NONE );

				meshBuilder.Position3f( -1.0f, -1.0f, -1.0f );
				meshBuilder.TexCoord2f( 0, 0.0f, 1.0f );
				meshBuilder.AdvanceVertex();
				meshBuilder.Position3f( -1.0f, 1.0f, -1.0f );
				meshBuilder.TexCoord2f( 0, 0.0f, 0.0f );
				meshBuilder.AdvanceVertex();
				meshBuilder.Position3f( 1.0f, 1.0f, -1.0f );
				meshBuilder.TexCoord2f( 0, 1.0f, 0.0f );
				meshBuilder.AdvanceVertex();
				meshBuilder.Position3f( 1.0f, -1.0f, -1.0f );
				meshBuilder.TexCoord2f( 0, 1.0f, 1.0f );
				meshBuilder.AdvanceVertex();

				meshBuilder.Position3f( -1.0f, -1.0f, 1.0f );
				meshBuilder.TexCoord2f( 0, 0.0f, 1.0f );
				meshBuilder.AdvanceVertex();
				meshBuilder.Position3f( 1.0f, -1.0f, 1.0f );
				meshBuilder.TexCoord2f( 0, 1.0f, 1.0f );
				meshBuilder.AdvanceVertex();
				meshBuilder.Position3f( 1.0f, 1.0f, 1.0f );
				meshBuilder.TexCoord2f( 0, 1.0f, 0.0f );
				meshBuilder.AdvanceVertex();
				meshBuilder.Position3f( -1.0f, 1.0f, 1.0f );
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
			}

			if ( !m_pMeshes49c[3] )
			{
				m_pMeshes49c[3] = pRenderContext->CreateStaticMesh( VERTEX_POSITION | VERTEX_TEXCOORD_SIZE( 0, 2 ), TEXTURE_GROUP_RENDER_TARGET );
				meshBuilder.Begin( m_pMeshes49c[3], MATERIAL_QUADS, 6 );
				meshBuilder.SetCompressionType( VERTEX_COMPRESSION_NONE );

				meshBuilder.Position3f( -1.0f, -1.0f, -1.0f );
				meshBuilder.TexCoord2f( 0, 0.0f, 1.0f );
				meshBuilder.AdvanceVertex();
				meshBuilder.Position3f( -1.0f, 1.0f, -1.0f );
				meshBuilder.TexCoord2f( 0, 0.0f, 0.0f );
				meshBuilder.AdvanceVertex();
				meshBuilder.Position3f( 1.0f, 1.0f, -1.0f );
				meshBuilder.TexCoord2f( 0, 1.0f, 0.0f );
				meshBuilder.AdvanceVertex();
				meshBuilder.Position3f( 1.0f, -1.0f, -1.0f );
				meshBuilder.TexCoord2f( 0, 1.0f, 1.0f );
				meshBuilder.AdvanceVertex();

				meshBuilder.Position3f( -1.0f, -1.0f, 1.0f );
				meshBuilder.TexCoord2f( 0, 0.0f, 1.0f );
				meshBuilder.AdvanceVertex();
				meshBuilder.Position3f( 1.0f, -1.0f, 1.0f );
				meshBuilder.TexCoord2f( 0, 1.0f, 1.0f );
				meshBuilder.AdvanceVertex();
				meshBuilder.Position3f( 1.0f, 1.0f, 1.0f );
				meshBuilder.TexCoord2f( 0, 1.0f, 0.0f );
				meshBuilder.AdvanceVertex();
				meshBuilder.Position3f( -1.0f, 1.0f, 1.0f );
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
			}

			if ( !m_pMesh6d8 )
			{
				m_pMesh6d8 = pRenderContext->CreateStaticMesh( VERTEX_POSITION | VERTEX_TEXCOORD_SIZE( 0, 2 ), TEXTURE_GROUP_RENDER_TARGET );
				meshBuilder.Begin( m_pMesh6d8, MATERIAL_QUADS, 6 );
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
			}
		}
		return true;
	}

	return false;
}

void CNewPostProcess::RemoveGodRaysDir( newGodRaysDir_t *pRays )
{
	m_GodRaysDir.FindAndFastRemove( pRays );
}

void CNewPostProcess::RemoveLensflare( C_Lensflare *pFlare )
{
	m_Lensflares.FindAndFastRemove( pFlare );
}

void CNewPostProcess::RemoveGodRaysPoint( newGodRaysPoint_t *pRays )
{
	m_GodRaysPoint.FindAndFastRemove( pRays );
}

void CNewPostProcess::RemoveGodRaysSpot( newGodRaysSpot_t *pRays )
{
	m_GodRaysSpot.FindAndFastRemove( pRays );
}

void CNewPostProcess::SetXogGlobal( C_NewXogGlobal *pXog )
{
	if ( m_pXogGlobal )
	{
		Error( "NewPostProcess: Only 1 XogGlobal  & 1 XogGlobal_SKYONLY Entity Allowed PerMap \n" );
		return;
	}
	m_pXogGlobal = pXog;
}

void CNewPostProcess::SetXogSkyOnly( C_NewXogGlobal *pXog )
{
	if ( m_pXogSkyOnly )
	{
		Error( "NewPostProcess: Only 1 XogGlobal  & 1 XogGlobal_SKYONLY Entity Allowed PerMap \n" );
		return;
	}
	m_pXogSkyOnly = pXog;
}

void CNewPostProcess::RemoveXogGlobal( C_NewXogGlobal *pXog )
{
	m_pXogGlobal = NULL;
}

void CNewPostProcess::RemoveXogSkyOnly( C_NewXogGlobal *pXog )
{
	m_pXogSkyOnly = NULL;
}

void CNewPostProcess::RemoveXogVolume( C_NewXogVolume *pXog )
{
	m_XogVolumes.FindAndFastRemove( pXog );
}

void CNewPostProcess::AddXogVolume( C_NewXogVolume *pXog )
{
	if ( m_XogVolumes.Count() >= 32 )
	{
		Error( "NewPostProcess: XOG LOCAL Limit Reached \n" );
		return;
	}
	m_XogVolumes.AddToTail( pXog );
}

void CNewPostProcess::AddGodRaysDir( newGodRaysDir_t *pRays )
{
	if ( m_GodRaysDir.Count() >= 4 )
	{
		Error( "NewPostProcess: SunShaft Limit Reached \n" );
		return;
	}
	m_GodRaysDir.AddToTail( pRays );
}

void CNewPostProcess::AddLensflare( C_Lensflare *pFlare )
{
	if ( m_Lensflares.Count() >= 4 )
	{
		Error( "NewPostProcess: SunShaft Limit Reached \n" );
		return;
	}
	m_Lensflares.AddToTail( pFlare );
}

void CNewPostProcess::AddGodRaysPoint( newGodRaysPoint_t *pRays )
{
	if ( m_GodRaysPoint.Count() >= 64 )
	{
		Error( "NewPostProcess: PointShaft Limit Reached \n" );
		return;
	}
	m_GodRaysPoint.AddToTail( pRays );
}

void CNewPostProcess::AddGodRaysSpot( newGodRaysSpot_t *pRays )
{
	if ( m_GodRaysSpot.Count() >= 64 )
	{
		Error( "NewPostProcess: SpotShaft Limit Reached \n" );
		return;
	}
	m_GodRaysSpot.AddToTail( pRays );
}

void CNewPostProcess::DrawXog( NewXogParams_t *pParams, const bool *pFlags, bool bOutside, float flWidth, float flHeight )
{
	CMatRenderContextPtr pRenderContext( materials );
	pRenderContext->SetXogState( *(GPU_XogState_t *)pParams );
	ITexture *pDepthTexture = pFlags[0] ? g_NewRenderer.m_GBufDepth : g_NewRenderer.m_GBufDepth2;

	switch ( pParams->m_nType )
	{
	case XOG_TYPE_GLOBAL:
		if ( pFlags[14] )
		{
			pRenderContext->PushRenderTargetAndViewport( pRenderContext->GetRenderTarget(), pDepthTexture, 0, 0, (int)flWidth, (int)flHeight );
			pRenderContext->CullMode( MATERIAL_CULLMODE_NONE );
			pRenderContext->Bind( m_pMaterials6b0[pParams->m_nReserved][XOG_TYPE_GLOBAL] );
			m_pMeshes49c[0]->Draw();
			pRenderContext->PopRenderTargetAndViewport();
		}
		break;

	case XOG_TYPE_SKYONLY:
		if ( pFlags[13] )
		{
			pRenderContext->PushRenderTargetAndViewport( pRenderContext->GetRenderTarget(), pDepthTexture, 0, 0, (int)flWidth, (int)flHeight );
			pRenderContext->CullMode( MATERIAL_CULLMODE_CW );
			pRenderContext->Bind( m_pMaterials6b0[pParams->m_nReserved][XOG_TYPE_SKYONLY] );
			m_pMesh6d8->Draw();
			pRenderContext->PopRenderTargetAndViewport();
		}
		break;

	case XOG_TYPE_GLOBAL_HEIGHT:
		if ( pFlags[14] )
		{
			pRenderContext->PushRenderTargetAndViewport( pRenderContext->GetRenderTarget(), pDepthTexture, 0, 0, (int)flWidth, (int)flHeight );
			pRenderContext->CullMode( MATERIAL_CULLMODE_NONE );
			pRenderContext->Bind( m_pMaterials6b0[pParams->m_nReserved][XOG_TYPE_GLOBAL] );
			m_pMeshes49c[0]->Draw();
			pRenderContext->PopRenderTargetAndViewport();
		}
		if ( pFlags[13] )
		{
			pRenderContext->PushRenderTargetAndViewport( pRenderContext->GetRenderTarget(), pDepthTexture, 0, 0, (int)flWidth, (int)flHeight );
			pRenderContext->CullMode( MATERIAL_CULLMODE_CW );
			pRenderContext->Bind( m_pMaterials6b0[pParams->m_nReserved][XOG_TYPE_GLOBAL_HEIGHT] );
			m_pMesh6d8->Draw();
			pRenderContext->PopRenderTargetAndViewport();
		}
		break;

	case XOG_TYPE_VOLUME:
	case XOG_TYPE_VOLUME_HEIGHT:
		pRenderContext->PushRenderTargetAndViewport( pRenderContext->GetRenderTarget(), pDepthTexture, 0, 0, (int)flWidth, (int)flHeight );
		pRenderContext->CullMode( bOutside ? MATERIAL_CULLMODE_CCW : MATERIAL_CULLMODE_CW );
		pRenderContext->Bind( m_pMaterials6b0[pParams->m_nReserved][pParams->m_nType] );
		m_pMesh6d8->Draw();
		pRenderContext->PopRenderTargetAndViewport();
		break;
	}

	if ( np_xog_debug_rt_on.GetBool() )
	{
		if ( pParams->m_nType < XOG_TYPE_SKYONLY )
		{
			pRenderContext->PushRenderTargetAndViewport( m_Texture6dc, g_NewRenderer.m_GBufDepth, 0, 0, (int)flWidth, (int)flHeight );
			pRenderContext->ClearColor4ub( 0, 0, 0, 255 );
			pRenderContext->CullMode( MATERIAL_CULLMODE_NONE );
			pRenderContext->ClearBuffers( true, false );
			pRenderContext->Bind( m_pMaterials6b0[pParams->m_nReserved][pParams->m_nType] );
			m_pMeshes49c[0]->Draw();
		}
		else
		{
			if ( pParams->m_nType < XOG_TYPE_VOLUME )
			{
				pRenderContext->PushRenderTargetAndViewport( m_Texture6dc, g_NewRenderer.m_GBufDepth, 0, 0, (int)flWidth, (int)flHeight );
				pRenderContext->ClearColor4ub( 0, 0, 0, 255 );
				pRenderContext->CullMode( pParams->m_nType == XOG_TYPE_SKYONLY ? MATERIAL_CULLMODE_CW : MATERIAL_CULLMODE_CCW );
			}
			else
			{
				pRenderContext->SetXogState( *(GPU_XogState_t *)pParams );
				pRenderContext->PushRenderTargetAndViewport( m_Texture6dc, g_NewRenderer.m_GBufDepth, 0, 0, (int)flWidth, (int)flHeight );
				pRenderContext->ClearColor4ub( 0, 0, 0, 255 );
				pRenderContext->CullMode( bOutside ? MATERIAL_CULLMODE_CCW : MATERIAL_CULLMODE_CW );
			}
			pRenderContext->ClearBuffers( true, false );
			pRenderContext->Bind( m_pMaterials6b0[pParams->m_nReserved][pParams->m_nType] );
			m_pMesh6d8->Draw();
		}
		pRenderContext->PopRenderTargetAndViewport();
	}

	pRenderContext->CullMode( MATERIAL_CULLMODE_NONE );
}

CNewPostProcess::CNewPostProcess() : CAutoGameSystem( NULL )
{
	m_bUnknown32c = false;
	m_bUnknown32d = false;
	m_bUnknown32e = false;
	m_bActive = false;
	m_bUnknown330 = false;
	m_bUnknown331 = false;
	m_pGRMaskMaterials[0] = NULL;
	m_pGRBlurMaterials[0] = NULL;
	for ( int i = 0; i < 4; i++ )
	{
		m_pGRFinalMaterials[i] = NULL;
	}
	m_pGRDiskMaterial = NULL;
	m_pMaterial480 = NULL;
	m_pMaterial484 = NULL;
	m_pMaterial488 = NULL;
	m_pMeshes49c[0] = NULL;
	m_pMeshes49c[1] = NULL;
	m_pMeshes49c[2] = NULL;
	m_pMeshes49c[3] = NULL;
	m_flUnknown334 = 1.0f;
	m_flUnknown338 = 1.0f;
	memset( &m_XogParams, 0, sizeof( m_XogParams ) );
	for ( int i = 0; i < 2; i++ )
	{
		for ( int j = 0; j < 5; j++ )
		{
			m_pMaterials6b0[i][j] = NULL;
		}
	}
	m_bUnknown4ac = false;
	m_pMaterials704[0] = NULL;
	m_pMaterials704[1] = NULL;
	m_pMaterials704[2] = NULL;
	m_pMaterials704[3] = NULL;
	m_nUnknown6e0[0] = 0;
	m_nUnknown6e0[1] = 0;
	m_nUnknown6e0[2] = 0;
	m_pXogGlobal = NULL;
	m_pXogSkyOnly = NULL;
}

static char s_szGRMask[4][32] = { "__grmask0", "__grmask1", "__grmask2", "__grmask3" };
static char s_szGRBlur[4][32] = { "__grblur0", "__grblur1", "__grblur2", "__grblur3" };
static char s_szGRFinal[4][32] = { "__grfinal0", "__grfinal1", "__grfinal2", "__grfinal3" };
static char s_szGBXog[13][32] = { "__gbxog0", "__gbxog1", "__gbxog2", "__gbxog3", "__gbxog4",
	"__gbxog0_Grad1D", "__gbxog1_Grad1D", "__gbxog2_Grad1D", "__gbxog3_Grad1D",
	"__gbxog0_Grad2D", "__gbxog1_Grad2D", "__gbxog2_Grad2D", "__gbxog3_Grad2D" };
static char s_szGBXogBlend[13][32] = { "__m_gbxog0", "__m_gbxog1", "__m_gbxog2", "__m_gbxog3", "__m_gbxog4",
	"__m_gbxog0_Grad1D", "__m_gbxog1_Grad1D", "__m_gbxog2_Grad1D", "__m_gbxog3_Grad1D",
	"__m_gbxog0_Grad2D", "__m_gbxog1_Grad2D", "__m_gbxog2_Grad2D", "__m_gbxog3_Grad2D" };

void CNewPostProcess::InitializeCustomRenderTargets( IMaterialSystem *pMaterialSystem )
{
	Msg( "NewPostProcess: InitializeCusRT Called \n" );
	if ( !m_bActive || !m_bUnknown331 )
		return;

	if ( m_bUnknown32d )
	{
		Error( "NewPostProcess: Already Initialized? \n" );
		return;
	}

	bool bFailed = false;

	for ( int i = 0; i < 4; i++ )
	{
		if ( i == 0 )
		{
			KeyValues *pKeyValues = new KeyValues( "grmask" );
			m_pGRMaskMaterials[0] = g_pMaterialSystem->FindProceduralMaterial( s_szGRMask[0], TEXTURE_GROUP_OTHER, pKeyValues );
			m_pGRMaskMaterials[0]->IncrementReferenceCount();

			pKeyValues = new KeyValues( "grblur" );
			m_pGRBlurMaterials[0] = g_pMaterialSystem->FindProceduralMaterial( s_szGRBlur[0], TEXTURE_GROUP_OTHER, pKeyValues );
			m_pGRBlurMaterials[0]->IncrementReferenceCount();
		}

		KeyValues *pKeyValues = new KeyValues( "grfinal" );
		pKeyValues->SetInt( "$LightType", i );
		m_pGRFinalMaterials[i] = g_pMaterialSystem->FindProceduralMaterial( s_szGRFinal[i], TEXTURE_GROUP_OTHER, pKeyValues );
		m_pGRFinalMaterials[i]->IncrementReferenceCount();
	}

	KeyValues *pKeyValues = new KeyValues( "grdisk" );
	m_pGRDiskMaterial = g_pMaterialSystem->FindProceduralMaterial( "__grDisk0", TEXTURE_GROUP_OTHER, pKeyValues );
	m_pGRDiskMaterial->IncrementReferenceCount();

	pKeyValues = new KeyValues( "fpsindicator" );
	m_pMaterial480 = g_pMaterialSystem->FindProceduralMaterial( "__fpsindicator", TEXTURE_GROUP_OTHER, pKeyValues );
	m_pMaterial480->IncrementReferenceCount();

	pKeyValues = new KeyValues( "copyshader" );
	m_pMaterial484 = g_pMaterialSystem->FindProceduralMaterial( "__copyshader_Simple", TEXTURE_GROUP_OTHER, pKeyValues );
	m_pMaterial484->IncrementReferenceCount();

	pKeyValues = new KeyValues( "copyshader" );
	pKeyValues->SetInt( "$ALPHA_TEST", 2 );
	pKeyValues->SetInt( "$COPY_ALPHA", 1 );
	m_pMaterial488 = g_pMaterialSystem->FindProceduralMaterial( "__copyshader_AlphaTest001", TEXTURE_GROUP_OTHER, pKeyValues );
	m_pMaterial488->IncrementReferenceCount();

	for ( int i = 0; i < 2; i++ )
	{
		for ( int j = 0; j < 5; j++ )
		{
			pKeyValues = new KeyValues( "gbxog" );
			pKeyValues->SetInt( "$XOG_TYPE", j );
			pKeyValues->SetInt( "$XOG_BLEND_TYPE", i );
			if ( i == 0 )
				m_pMaterials6b0[0][j] = g_pMaterialSystem->FindProceduralMaterial( s_szGBXog[j], TEXTURE_GROUP_OTHER, pKeyValues );
			else
				m_pMaterials6b0[i][j] = g_pMaterialSystem->FindProceduralMaterial( s_szGBXogBlend[j], TEXTURE_GROUP_OTHER, pKeyValues );
			m_pMaterials6b0[i][j]->IncrementReferenceCount();
		}
	}

	m_Texture490.Init( pMaterialSystem->CreateNamedRenderTargetTextureEx2( "_rt_lsMask", 1, 1, RT_SIZE_FULL_FRAME_BUFFER, IMAGE_FORMAT_R16F, MATERIAL_RT_DEPTH_NONE,
		TEXTUREFLAGS_TRILINEAR | TEXTUREFLAGS_CLAMPS | TEXTUREFLAGS_CLAMPT, CREATERENDERTARGETFLAGS_NOEDRAM ) );
	if ( !m_Texture490.IsValid() )
	{
		Msg( "Cant Initiate lsMask \n" );
		bFailed = true;
	}
	m_Textures494[0].Init( pMaterialSystem->CreateNamedRenderTargetTextureEx2( "_rt_lsBlur0", 1, 1, RT_SIZE_FULL_FRAME_BUFFER, IMAGE_FORMAT_R16F, MATERIAL_RT_DEPTH_NONE,
		TEXTUREFLAGS_TRILINEAR | TEXTUREFLAGS_CLAMPS | TEXTUREFLAGS_CLAMPT, CREATERENDERTARGETFLAGS_NOEDRAM ) );
	if ( !m_Textures494[0].IsValid() )
	{
		Msg( "Cant Initiate lsBlur 0 \n" );
		bFailed = true;
	}
	m_Textures494[1].Init( pMaterialSystem->CreateNamedRenderTargetTextureEx2( "_rt_lsBlur1", 1, 1, RT_SIZE_FULL_FRAME_BUFFER, IMAGE_FORMAT_R16F, MATERIAL_RT_DEPTH_NONE,
		TEXTUREFLAGS_TRILINEAR | TEXTUREFLAGS_CLAMPS | TEXTUREFLAGS_CLAMPT, CREATERENDERTARGETFLAGS_NOEDRAM ) );
	if ( !m_Textures494[1].IsValid() )
	{
		Msg( "Cant Initiate lsBlur 1 \n" );
		bFailed = true;
	}
	m_Texture48c.Init( pMaterialSystem->CreateNamedRenderTargetTextureEx2( "_rt_lsScene", 1, 1, RT_SIZE_FULL_FRAME_BUFFER, IMAGE_FORMAT_RGB888, MATERIAL_RT_DEPTH_NONE,
		TEXTUREFLAGS_TRILINEAR | TEXTUREFLAGS_CLAMPS | TEXTUREFLAGS_CLAMPT, CREATERENDERTARGETFLAGS_NOEDRAM ) );
	if ( !m_Texture48c.IsValid() )
	{
		Msg( "Cant Initiate lsBlur \n" );
		bFailed = true;
	}
	m_Texture6dc.Init( pMaterialSystem->CreateNamedRenderTargetTextureEx2( "_rt_gbXog", 1, 1, RT_SIZE_FULL_FRAME_BUFFER, IMAGE_FORMAT_RGBA8888, MATERIAL_RT_DEPTH_NONE,
		TEXTUREFLAGS_TRILINEAR | TEXTUREFLAGS_CLAMPS | TEXTUREFLAGS_CLAMPT, CREATERENDERTARGETFLAGS_NOEDRAM ) );
	if ( !m_Texture6dc.IsValid() )
	{
		Msg( "Cant Initiate Xog RT \n" );
		bFailed = true;
	}

	int nWidth = 0, nHeight = 0;
	pMaterialSystem->GetBackBufferDimensions( nWidth, nHeight );
	m_nUnknown6e0[1] = nWidth / m_nUnknown6e0[0];
	m_nUnknown6e0[2] = nHeight / m_nUnknown6e0[0];

	m_Texture6ec.Init( "dev/XbowNewRGB", TEXTURE_GROUP_CLIENT_EFFECTS, true );
	if ( !m_Texture6ec.IsValid() )
	{
		Msg( "Cant Initiate TexScopeRGB \n" );
		bFailed = true;
	}
	m_Texture6f0.Init( "dev/XbowNew_scope_normal", TEXTURE_GROUP_CLIENT_EFFECTS, true );
	if ( !m_Texture6f0.IsValid() )
	{
		Msg( "Cant Initiate TexScopeDistortTex \n" );
		bFailed = true;
	}
	m_Texture6f4.Init( "dev/XbowNewStencil", TEXTURE_GROUP_CLIENT_EFFECTS, true );
	if ( !m_Texture6f4.IsValid() )
	{
		Msg( "Cant Initiate TexScopeStencil \n" );
		bFailed = true;
	}
	m_Texture6f8.Init( pMaterialSystem->CreateNamedRenderTargetTextureEx2( "_rt_xbow_scene_small", m_nUnknown6e0[1], m_nUnknown6e0[2], RT_SIZE_NO_CHANGE, IMAGE_FORMAT_RGBA8888, MATERIAL_RT_DEPTH_NONE,
		TEXTUREFLAGS_TRILINEAR | TEXTUREFLAGS_CLAMPS | TEXTUREFLAGS_CLAMPT, CREATERENDERTARGETFLAGS_NOEDRAM ) );
	if ( !m_Texture6f8.IsValid() )
	{
		Msg( "Cant Initiate _rt_xbow_scene_small \n" );
		bFailed = true;
	}
	m_Texture6fc.Init( pMaterialSystem->CreateNamedRenderTargetTextureEx2( "_rt_xbow_scene_blurX", m_nUnknown6e0[1], m_nUnknown6e0[2], RT_SIZE_NO_CHANGE, IMAGE_FORMAT_RGBA8888, MATERIAL_RT_DEPTH_NONE,
		TEXTUREFLAGS_TRILINEAR | TEXTUREFLAGS_CLAMPS | TEXTUREFLAGS_CLAMPT, CREATERENDERTARGETFLAGS_NOEDRAM ) );
	if ( !m_Texture6fc.IsValid() )
	{
		Msg( "Cant Initiate _rt_xbow_scene_blurX \n" );
		bFailed = true;
	}
	m_Texture700.Init( pMaterialSystem->CreateNamedRenderTargetTextureEx2( "_rt_xbow_scene_blurY", m_nUnknown6e0[1], m_nUnknown6e0[2], RT_SIZE_NO_CHANGE, IMAGE_FORMAT_RGBA8888, MATERIAL_RT_DEPTH_NONE,
		TEXTUREFLAGS_TRILINEAR | TEXTUREFLAGS_CLAMPS | TEXTUREFLAGS_CLAMPT, CREATERENDERTARGETFLAGS_NOEDRAM ) );
	if ( !m_Texture700.IsValid() )
	{
		Msg( "Cant Initiate _rt_xbow_scene_blurY \n" );
		bFailed = true;
	}

	pKeyValues = new KeyValues( "Downsample" );
	pKeyValues->SetInt( "$NEW_VER", 1 );
	m_pMaterials704[0] = g_pMaterialSystem->FindProceduralMaterial( "__Downsample_Scope", TEXTURE_GROUP_OTHER, pKeyValues );
	m_pMaterials704[0]->IncrementReferenceCount();

	pKeyValues = new KeyValues( "xbownewscope_gather" );
	m_pMaterials704[1] = g_pMaterialSystem->FindProceduralMaterial( "__xbownewscope_gather", TEXTURE_GROUP_OTHER, pKeyValues );
	m_pMaterials704[1]->IncrementReferenceCount();

	m_pMaterials704[2] = materials->FindMaterial( "dev/blurfilterx_scope", TEXTURE_GROUP_OTHER, true );
	m_pMaterials704[2]->IncrementReferenceCount();
	m_pMaterials704[3] = materials->FindMaterial( "dev/blurfiltery_scope", TEXTURE_GROUP_OTHER, true );
	m_pMaterials704[3]->IncrementReferenceCount();

	m_bUnknown32d = !bFailed;
	m_bUnknown330 = !bFailed;
}

void CNewPostProcess::ShutdownCustomRenderTargets()
{
	Msg( "NewPostProcess: ShutdownCustomRenderTargets Called \n" );
	if ( !m_bUnknown331 )
	{
		Msg( "NewPostProcess: ShutdownCustomRenderTargets Called OUTSIDE of SCENE ??? \n" );
		return;
	}

	if ( !m_bUnknown32d )
		return;

	for ( int i = 0; i < 4; i++ )
	{
		if ( i == 0 )
		{
			m_pGRMaskMaterials[i]->DecrementReferenceCount();
			m_pGRMaskMaterials[i] = NULL;
			m_pGRBlurMaterials[i]->DecrementReferenceCount();
			m_pGRBlurMaterials[i] = NULL;
		}
	}
	for ( int i = 0; i < 4; i++ )
	{
		m_pGRFinalMaterials[i]->DecrementReferenceCount();
		m_pGRFinalMaterials[i] = NULL;
	}
	m_pGRDiskMaterial->DecrementReferenceCount();
	m_pGRDiskMaterial = NULL;
	if ( m_pMaterial480 )
	{
		m_pMaterial480->DecrementReferenceCount();
		m_pMaterial480 = NULL;
	}
	if ( m_pMaterial484 )
	{
		m_pMaterial484->DecrementReferenceCount();
		m_pMaterial484 = NULL;
	}
	if ( m_pMaterial488 )
	{
		m_pMaterial488->DecrementReferenceCount();
		m_pMaterial488->DeleteIfUnreferenced();
		m_pMaterial488 = NULL;
	}
	m_Texture490.Shutdown( false );
	m_Textures494[0].Shutdown( false );
	m_Textures494[1].Shutdown( false );
	m_Texture48c.Shutdown( false );
	for ( int i = 0; i < 2; i++ )
	{
		for ( int j = 0; j < 5; j++ )
		{
			if ( m_pMaterials6b0[i][j] )
			{
				m_pMaterials6b0[i][j]->DecrementReferenceCount();
				m_pMaterials6b0[i][j] = NULL;
			}
		}
	}
#ifdef OSX
	// The crossbow passes can leave a scope texture in the scene depth slot.
	CMatRenderContextPtr pRenderContext( materials );
	pRenderContext->Flush();
	pRenderContext->SetGBufferTexDepth( NULL );
#endif
#line 1050
	m_Texture6dc.Shutdown( false );
	m_Texture6ec.Shutdown( false );
	m_Texture6f0.Shutdown( false );
	m_Texture6f4.Shutdown( false );
	m_Texture6f8.Shutdown( false );
	m_Texture6fc.Shutdown( false );
	m_Texture700.Shutdown( false );
	if ( m_pMaterials704[0] )
	{
		m_pMaterials704[0]->DecrementReferenceCount();
		m_pMaterials704[0]->DeleteIfUnreferenced();
		m_pMaterials704[0] = NULL;
	}
	if ( m_pMaterials704[1] )
	{
		m_pMaterials704[1]->DecrementReferenceCount();
		m_pMaterials704[1] = NULL;
	}
	if ( m_pMaterials704[2] )
	{
		m_pMaterials704[2]->DecrementReferenceCount();
		m_pMaterials704[2]->DeleteIfUnreferenced();
		m_pMaterials704[2] = NULL;
	}
	if ( m_pMaterials704[3] )
	{
		m_pMaterials704[3]->DecrementReferenceCount();
		m_pMaterials704[3]->DeleteIfUnreferenced();
		m_pMaterials704[3] = NULL;
	}
	m_bUnknown32d = false;
	m_bUnknown330 = false;
}

void CNewPostProcess::RenderXog( const CViewSetup &view, const bool *pFlags )
{
	static CUtlVector< C_NewXogVolume * > s_Volumes;
	s_Volumes.RemoveAll();

	if ( pFlags[15] )
	{
		for ( int i = 0; i < m_XogVolumes.Count(); i++ )
		{
			if ( m_XogVolumes[i]->m_bDrawnThisFrame )
				s_Volumes.AddToTail( m_XogVolumes[i] );
		}
		s_Volumes.Sort( XogVolumeSortFunc );
	}
	int nVolumes = s_Volumes.Count();

	CMatRenderContextPtr pRenderContext( materials );
	pRenderContext->SetStencilEnable( false );
	pRenderContext->SetStencilReferenceValue( 0 );
	pRenderContext->SetStencilCompareFunction( STENCILCOMPARISONFUNCTION_EQUAL );
	pRenderContext->SetStencilPassOperation( STENCILOPERATION_INCR );
	pRenderContext->SetStencilZFailOperation( STENCILOPERATION_KEEP );
	pRenderContext->SetStencilFailOperation( STENCILOPERATION_KEEP );
	pRenderContext->SetStencilTestMask( 0xf );
	pRenderContext->SetStencilWriteMask( 0xf );
	pRenderContext->SetGBufferState( g_NewRenderer.m_GBufferState );

	for ( int i = 0; i < nVolumes; i++ )
	{
		bool bOutside = false;
		if ( s_Volumes[i]->GetXogParams( &m_XogParams ) <= 0 )
			continue;

		if ( !np_xog_debug_vol_force_inside.GetBool() )
		{
			float flThreshold = np_xog_vol_check_threshold.GetFloat();
			Vector vecExtents = Vector( flThreshold, flThreshold, flThreshold ) + m_XogParams.m_vecExtents;
			bOutside = !IsPointInBounds( view.origin, m_XogParams.m_vecCenter - vecExtents, m_XogParams.m_vecCenter + vecExtents );
		}

		Vector vecOrigin = view.origin;
		Vector vecForward;
		AngleVectors( view.angles, &vecForward );
		m_XogParams.m_vVolumeParams.AsVector3D() = vecForward;
		m_XogParams.m_vecCenter = vecOrigin;
		m_XogParams.m_flPad0 = ( bOutside ? 1 : 0 );
		if ( m_XogParams.m_nColorMode > 0 )
			m_XogParams.m_nColorMode = 0;

		DrawXog( &m_XogParams, pFlags, bOutside, view.width, view.height );
	}

	MaterialHeightClipMode_t nHeightClipMode = pRenderContext->GetHeightClipMode();
	if ( pFlags[7] )
		pRenderContext->SetHeightClipMode( MATERIAL_HEIGHTCLIPMODE_DISABLE );

	if ( pFlags[13] && m_pXogSkyOnly )
	{
		int nResult = m_pXogSkyOnly->GetXogParams( &m_XogParams );
		m_XogParams.m_vecCenter = view.origin;
		m_XogParams.m_vecExtents = Vector( 1.0f, 1.0f, 1.0f ) * ( view.zFar - view.zNear - 6000.0f ) / sqrtf( 2.0f );
		if ( nResult > 0 )
		{
			if ( m_XogParams.m_nColorMode > 0 )
			{
				if ( m_pXogSkyOnly->GetGradTexture().IsValid() )
					pRenderContext->SetXogGradientTex( m_pXogSkyOnly->GetGradTexture() );
				else
					m_XogParams.m_nColorMode = 0;
			}
			DrawXog( &m_XogParams, pFlags, false, view.width, view.height );
		}
	}

	if ( m_pXogGlobal )
	{
		int nResult = m_pXogGlobal->GetXogParams( &m_XogParams );
		if ( m_XogParams.m_nType == XOG_TYPE_GLOBAL_HEIGHT )
		{
			m_XogParams.m_vecCenter = view.origin;
			m_XogParams.m_vecExtents = Vector( 1.0f, 1.0f, 1.0f ) * ( view.zFar - 1.0f ) / sqrtf( 2.0f );
		}
		if ( nResult > 0 )
		{
			if ( m_XogParams.m_nColorMode > 0 )
			{
				if ( m_pXogGlobal->GetGradTexture().IsValid() )
					pRenderContext->SetXogGradientTex( m_pXogGlobal->GetGradTexture() );
				else
					m_XogParams.m_nColorMode = 0;
			}
			DrawXog( &m_XogParams, pFlags, false, view.width, view.height );
		}
	}

	pRenderContext->SetStencilEnable( false );
	if ( pFlags[7] )
		pRenderContext->SetHeightClipMode( nHeightClipMode );
}

// pFlags is the caller's per-view block: [0] main view gbuffer, [4] main view, [8] height clip off,
// [9] crossbow scope allowed, [11] directional god rays, [12] point god rays.
static FORCEINLINE bool ShouldRenderScopePostProcess()
{
	C_BlackMesaPlayer *pPlayer = static_cast< C_BlackMesaPlayer * >( GetLocalOrObservedPlayer() );
	if ( pPlayer )
	{
		C_BlackMesaBaseWeapon *pWeapon = pPlayer->GetActiveBlackMesaWeapon();
#if defined( _MSC_VER ) || defined( PLATFORM_64BITS )
		if ( pWeapon && pWeapon->Has3DScope() && pWeapon->InIronsights() && !pPlayer->IsUsingClassicZoom() &&
			pWeapon->InIronsightsScopePostprocess() )
#else
		if ( pWeapon && pWeapon->Has3DScope() && pWeapon->InIronsights() && !*( (bool *)pPlayer + 0x17e4 ) &&
			!g_pGameRules->IsMultiplayer() && pWeapon->InIronsightsScopePostprocess() )
#endif
		{
			return true;
		}
	}
	return false;
}

void CNewPostProcess::Render( const CViewSetup &view, const bool *pFlags )
{
	VPROF_BUDGET( "CNewPostProcess::Render", "NEW_POSTPROCESS" );

	static ConVarRef nr_debug_force_lightstyle( "nr_debug_force_lightstyle" );
	static ConVarRef nr_fps_spam( "nr_fps_spam" );
	static NRPerfStats_t s_Stats( "postprocess" );
	s_Stats.Start();

	CViewRender *pView = CViewRender::GetMainView();

	if ( !m_bUnknown330 || np_quality.GetInt() <= 0 )
	{
		bool bScope = ShouldRenderScopePostProcess();
		if ( pView )
			pView->SetScopePostProcessActive( bScope );
		return;
	}

	CMatRenderContextPtr pRenderContext( materials );
	pRenderContext->SetGodRayBackBuffer( m_Texture48c );
	pRenderContext->SetGodRayBlur( m_Textures494[0] );
	pRenderContext->SetGodRayMask( m_Texture490 );

	VMatrix matWorldToView, matViewToProjection, matWorldToProjection;
	MatrixSetIdentity( matWorldToView );
	MatrixSetIdentity( matViewToProjection );
	MatrixSetIdentity( matWorldToProjection );
	view.ComputeViewMatrices( &matWorldToView, &matViewToProjection, &matWorldToProjection );

	m_GodRayState.m_flAspect = (float)m_Texture490->GetActualWidth() / (float)m_Texture490->GetActualHeight();

	if ( np_xog_pass_before_godrays.GetBool() )
		RenderXog( view, pFlags );

	CTextureReference depthTexture( pFlags[0] ? g_NewRenderer.m_GBufDepth : g_NewRenderer.m_GBufDepth2 );

	if ( np_gr_quality.GetInt() > 0 && pFlags[11] )
	{
		m_GodRayState.m_flData1 = 1.0f;
		for ( int i = 0; i < m_GodRaysDir.Count(); i++ )
		{
			newGodRaysDir_t *pRays = m_GodRaysDir[i];
			if ( pRays->m_bActive )
			{

			float flColor[4];
			UTIL_StringToFloatArray( flColor, 3, np_gr_angles.GetString() );
			static_cast< C_NewLightDir * >( pRays->m_pOwner )->UpdateGodRays();

			Vector vecPos;
			if ( np_gr_override_angles.GetInt() )
			{
				QAngle angRays( flColor[0], flColor[1], flColor[2] );
				angRays.x = -angRays.x;
				angRays.z = 0.0f;
				Vector vecForward;
				AngleVectors( angRays, &vecForward );
				vecPos = vecForward * -np_gr_pushbackdistance.GetFloat();
			}
			else
			{
				vecPos = pRays->m_vecDirection;
			}

			Vector4D vecScreen;
			matWorldToProjection.V4Mul( Vector4D( vecPos.x, vecPos.y, vecPos.z, 1.0f ), vecScreen );
			if ( vecScreen.z < 0.0f )
				continue;
			float flDepth = vecScreen.z / vecScreen.w;
			float flY = vecScreen.y / vecScreen.w;
			float flX;
			if ( flDepth < 0.0f )
				flX = -FLT_MAX;
			else
				flX = vecScreen.x / vecScreen.w;
			m_GodRayState.m_flScreenX = ( flX + 1.0f ) * 0.5f;
			m_GodRayState.m_flScreenY = ( 1.0f - flY ) * 0.5f;
			m_GodRayState.m_flDepth = 1.0f;

			if ( np_gr_override.GetInt() > 0 )
			{
				m_GodRayState.m_flDensity = np_gr_density.GetFloat();
				m_GodRayState.m_flWeight = np_gr_weight.GetFloat();
				m_GodRayState.m_flDecay = np_gr_decay.GetFloat();
				m_GodRayState.m_flExposure = np_gr_exposure.GetFloat();
				m_GodRayState.m_flRadius = np_gr_radius.GetFloat();
				m_GodRayState.m_flDistFactor = np_gr_distfactor.GetFloat();

				UTIL_StringToFloatArray( flColor, 4, np_gr_col_rays.GetString() );
				m_GodRayState.m_vecColorRays.x = GammaToLinearFullRange( flColor[0] / 255.0f );
				m_GodRayState.m_vecColorRays.y = GammaToLinearFullRange( flColor[1] / 255.0f );
				m_GodRayState.m_vecColorRays.z = GammaToLinearFullRange( flColor[2] / 255.0f );
				m_GodRayState.m_vecColorRays *= flColor[3] / 255.0f;

				UTIL_StringToFloatArray( flColor, 4, np_gr_col_inner.GetString() );
				m_GodRayState.m_vecColorInner.x = GammaToLinearFullRange( flColor[0] / 255.0f );
				m_GodRayState.m_vecColorInner.y = GammaToLinearFullRange( flColor[1] / 255.0f );
				m_GodRayState.m_vecColorInner.z = GammaToLinearFullRange( flColor[2] / 255.0f );
				m_GodRayState.m_vecColorInner *= flColor[3] / 255.0f;
				m_GodRayState.m_flInnerRadius = np_gr_inner.GetFloat() * m_GodRayState.m_flRadius;

				UTIL_StringToFloatArray( flColor, 4, np_gr_col_outer.GetString() );
				m_GodRayState.m_vecColorOuter.x = GammaToLinearFullRange( flColor[0] / 255.0f );
				m_GodRayState.m_vecColorOuter.y = GammaToLinearFullRange( flColor[1] / 255.0f );
				m_GodRayState.m_vecColorOuter.z = GammaToLinearFullRange( flColor[2] / 255.0f );
				m_GodRayState.m_vecColorOuter *= flColor[3] / 255.0f;
				m_GodRayState.m_flOuterWidth = m_GodRayState.m_flRadius - m_GodRayState.m_flInnerRadius;
			}
			else
			{
				m_GodRayState.m_flDensity = pRays->m_flDensity;
				m_GodRayState.m_flWeight = pRays->m_flWeight;
				m_GodRayState.m_flDecay = pRays->m_flDecay;
				m_GodRayState.m_flExposure = pRays->m_flExposure;
				m_GodRayState.m_flRadius = pRays->m_flDiskRadius;
				m_GodRayState.m_flDistFactor = pRays->m_flDistFactor;
				m_GodRayState.m_vecColorRays = pRays->m_vecColorRays;
				m_GodRayState.m_vecColorInner = pRays->m_vecColorInner;
				m_GodRayState.m_flInnerRadius = pRays->m_flDiskInnerSizePercent * m_GodRayState.m_flRadius;
				m_GodRayState.m_vecColorOuter = pRays->m_vecColorOuter;
				m_GodRayState.m_flOuterWidth = m_GodRayState.m_flRadius - m_GodRayState.m_flInnerRadius;
			}

			m_GodRayState._nBlurSampleCombo = np_gr_quality_sample_count.GetInt();
			pRenderContext->SetGodRayState( m_GodRayState );

			pRenderContext->PushRenderTargetAndViewport( pRenderContext->GetRenderTarget() );
			pRenderContext->CopyRenderTargetToTextureEx( m_Texture48c, 0, NULL, NULL );
			pRenderContext->PopRenderTargetAndViewport();

			pRenderContext->PushRenderTargetAndViewport( m_Texture490, g_NewRenderer.m_GBufDepth, 0, 0, view.width, view.height );
			pRenderContext->ClearColor4ub( 255, 255, 255, 255 );
			pRenderContext->CullMode( MATERIAL_CULLMODE_NONE );
			pRenderContext->ClearBuffers( true, false );
			pRenderContext->Bind( m_pGRMaskMaterials[0] );
			m_pMeshes49c[0]->Draw();
			pRenderContext->PopRenderTargetAndViewport();

			int nPasses = np_gr_quality_pass_count.GetInt();
			pRenderContext->SetGodRayMask( m_Texture490 );
			pRenderContext->SetGodRayBlur( m_Textures494[1] );
			pRenderContext->PushRenderTargetAndViewport( m_Textures494[1] );
			pRenderContext->Bind( m_pGRBlurMaterials[0] );
			m_pMeshes49c[0]->Draw();
			pRenderContext->PopRenderTargetAndViewport();
			for ( int j = 0; j < nPasses - 1; j++ )
			{
				if ( j % 2 == 0 )
				{
					pRenderContext->SetGodRayMask( m_Textures494[1] );
					pRenderContext->SetGodRayBlur( m_Textures494[0] );
					pRenderContext->PushRenderTargetAndViewport( m_Textures494[0] );
				}
				else
				{
					pRenderContext->SetGodRayMask( m_Textures494[0] );
					pRenderContext->SetGodRayBlur( m_Textures494[1] );
					pRenderContext->PushRenderTargetAndViewport( m_Textures494[1] );
				}
				pRenderContext->Bind( m_pGRBlurMaterials[0] );
				m_pMeshes49c[0]->Draw();
				pRenderContext->PopRenderTargetAndViewport();
			}

			pRenderContext->PushRenderTargetAndViewport( pRenderContext->GetRenderTarget() );
			pRenderContext->Bind( m_pGRFinalMaterials[2] );
			m_pMeshes49c[0]->Draw();
			pRenderContext->PopRenderTargetAndViewport();
			break;
			}
		}
	}

	MaterialHeightClipMode_t nHeightClipMode = pRenderContext->GetHeightClipMode();
	if ( pFlags[8] )
		pRenderContext->SetHeightClipMode( MATERIAL_HEIGHTCLIPMODE_DISABLE );

	if ( np_gr_quality.GetInt() > 0 && pFlags[12] )
	{
		m_GodRayState.m_flData1 = 1.0f;
		for ( int i = 0; i < m_GodRaysPoint.Count(); i++ )
		{
			newGodRaysPoint_t *pRays = m_GodRaysPoint[i];
			if ( !pRays->m_bActive )
				continue;

			static_cast< C_NewLightPoint * >( pRays->m_pOwner )->UpdateGodRays();

			Vector vecPos( pRays->m_vecOrigin );
			Vector4D vecScreen;
			matWorldToProjection.V4Mul( Vector4D( vecPos.x, vecPos.y, vecPos.z, 1.0f ), vecScreen );
			float flY = vecScreen.y / vecScreen.w;
			float flDepth = vecScreen.z / vecScreen.w;
			float flX;
			if ( flDepth < 0.0f )
			{
				flX = -FLT_MAX;
				flDepth = FLT_MAX;
			}
			else
			{
				flX = vecScreen.x / vecScreen.w;
			}
			m_GodRayState.m_flScreenX = ( flX + 1.0f ) * 0.5f;
			m_GodRayState.m_flScreenY = ( 1.0f - flY ) * 0.5f;
			m_GodRayState.m_flDepth = flDepth;

			if ( pRays->m_bEnableWorldSpace )
			{
				float flRadius = pRays->m_flDiskRadius;
				pRays->m_flDiskRadius = 0.5f;

				Vector vecDir = view.origin - pRays->m_vecOrigin;
				VectorNormalize( vecDir );
				QAngle angDir;
				VectorAngles( vecDir, angDir );

				VMatrix matRotate;
				MatrixSetIdentity( matRotate );
				matRotate.SetupMatrixOrgAngles( pRays->m_vecOrigin, angDir );
				VMatrix matScale;
				MatrixSetIdentity( matScale );
				matScale = matScale.Scale( Vector( flRadius, flRadius, flRadius ) );
				m_GodRayState.m_matWorldSpace = matRotate * matScale;
				m_GodRayState.m_matWorldToProjection = matWorldToProjection;
			}

			m_GodRayState.m_flDensity = pRays->m_flDensity;
			m_GodRayState.m_flWeight = pRays->m_flWeight;
			m_GodRayState.m_flDecay = pRays->m_flDecay;
			m_GodRayState.m_flExposure = pRays->m_flExposure;
			m_GodRayState.m_flRadius = 0.0f;
			m_GodRayState.m_flDistFactor = pRays->m_flDistFactor;
			m_GodRayState.m_vecColorRays = pRays->m_vecColorRays;
			m_GodRayState.m_vecColorInner = pRays->m_vecColorInner;
			m_GodRayState.m_flInnerRadius = 0.0f;
			m_GodRayState.m_vecColorOuter = pRays->m_vecColorOuter;
			m_GodRayState.m_flOuterWidth = 0.0f;
			m_GodRayState.m_vecEllipse0.x = pRays->m_flEll_FR_ConstA;
			m_GodRayState.m_vecEllipse0.y = pRays->m_flEll_FR_ConstB;
			m_GodRayState.m_vecEllipse0.z = pRays->m_flEll_SR_ConstA;
			m_GodRayState.m_vecEllipse0.w = pRays->m_flEll_SR_ConstB;
			m_GodRayState.m_vecEllipse1.x = pRays->m_flEll_RRF_ConstA;
			m_GodRayState.m_vecEllipse1.y = pRays->m_flEll_RRF_ConstB;
			m_GodRayState.m_vecEllipse1.z = pRays->m_flRotSpeed;
			m_GodRayState.m_vecEllipse1.w = pRays->m_flRotPatternFreq;
			m_GodRayState.bWorldSpace = pRays->m_bEnableWorldSpace;
			m_GodRayState.m_vecDiskParams.x = pRays->m_flAlphaDiskInner;
			m_GodRayState.m_vecDiskParams.y = pRays->m_flAlphaDiskOuter;
			m_GodRayState.m_vecDiskParams.z = (float)(unsigned int)pRays->m_bUseToneMapRays;
			m_GodRayState.m_vecDiskParams.w = (float)(unsigned int)pRays->m_bUseToneMapDisk;

			m_GodRayState._nBlurSampleCombo = np_gr_quality_sample_count.GetInt();
			pRenderContext->SetGodRayState( m_GodRayState );

			pRenderContext->PushRenderTargetAndViewport( pRenderContext->GetRenderTarget() );
			pRenderContext->CopyRenderTargetToTextureEx( m_Texture48c, 0, NULL, NULL );
			pRenderContext->PopRenderTargetAndViewport();

			pRenderContext->PushRenderTargetAndViewport( m_Texture490, g_NewRenderer.m_GBufDepth, 0, 0, view.width, view.height );
			pRenderContext->ClearColor4ub( 255, 255, 255, 255 );
			pRenderContext->CullMode( MATERIAL_CULLMODE_NONE );
			pRenderContext->ClearBuffers( true, false );
			pRenderContext->Bind( m_pGRMaskMaterials[0] );
			m_pMeshes49c[0]->Draw();
			pRenderContext->PopRenderTargetAndViewport();

			int nPasses = np_gr_quality_pass_count.GetInt();
			pRenderContext->SetGodRayMask( m_Texture490 );
			pRenderContext->SetGodRayBlur( m_Textures494[1] );
			pRenderContext->PushRenderTargetAndViewport( m_Textures494[1] );
			pRenderContext->Bind( m_pGRBlurMaterials[0] );
			m_pMeshes49c[0]->Draw();
			pRenderContext->PopRenderTargetAndViewport();
			for ( int j = 0; j < nPasses - 1; j++ )
			{
				if ( j % 2 == 0 )
				{
					pRenderContext->SetGodRayMask( m_Textures494[1] );
					pRenderContext->SetGodRayBlur( m_Textures494[0] );
					pRenderContext->PushRenderTargetAndViewport( m_Textures494[0] );
				}
				else
				{
					pRenderContext->SetGodRayMask( m_Textures494[0] );
					pRenderContext->SetGodRayBlur( m_Textures494[1] );
					pRenderContext->PushRenderTargetAndViewport( m_Textures494[1] );
				}
				pRenderContext->Bind( m_pGRBlurMaterials[0] );
				m_pMeshes49c[0]->Draw();
				pRenderContext->PopRenderTargetAndViewport();
			}

			pRenderContext->PushRenderTargetAndViewport( pRenderContext->GetRenderTarget() );
			int nMatIdx = pRays->m_nGodRaysType > 0 ? 3 : 0;
			pRenderContext->Bind( m_pGRFinalMaterials[nMatIdx] );
			m_pMeshes49c[0]->Draw();
			pRenderContext->PopRenderTargetAndViewport();
		}
	}

	if ( pFlags[8] )
		pRenderContext->SetHeightClipMode( nHeightClipMode );

	if ( !np_xog_pass_before_godrays.GetBool() )
		RenderXog( view, pFlags );

	if ( np_FPS_Indicator_enabled.GetBool() && pFlags[4] )
	{
		static NRPerfStats_t s_FPSStats( "FPSIndicatorStats" );
		s_FPSStats.End();
		s_FPSStats.Start();

		float flFPS = 1000.0f / s_FPSStats.m_flLast;
		float flWidth = view.width;
		float flHeight = view.height;
		if ( flFPS > 120.0f )
		{
			m_GodRayState.m_vecColorInner.Init( 1.0f, 1.0f, 1.0f );
			m_GodRayState.m_flInnerRadius = 0.9f;
			flWidth *= 0.1f;
			flHeight *= 0.1f;
		}
		else if ( flFPS > 59.0f )
		{
			m_GodRayState.m_vecColorInner.Init( 0.0f, 1.0f, 0.0f );
			m_GodRayState.m_flInnerRadius = 0.5f;
			flWidth *= 0.1f;
			flHeight *= 0.1f;
		}
		else if ( flFPS > 29.0f )
		{
			m_GodRayState.m_vecColorInner.Init( 1.0f, 1.0f, 0.0f );
			m_GodRayState.m_flInnerRadius = 0.4f;
			flWidth *= 0.2f;
			flHeight *= 0.2f;
		}
		else
		{
			m_GodRayState.m_vecColorInner.Init( 1.0f, 0.0f, 0.0f );
			m_GodRayState.m_flInnerRadius = 0.16f;
			flWidth *= 0.25f;
			flHeight *= 0.25f;
		}

		pRenderContext->SetGodRayState( m_GodRayState );
		pRenderContext->PushRenderTargetAndViewport( pRenderContext->GetRenderTarget() );
		pRenderContext->DrawScreenSpaceRectangle( m_pMaterial480, 0, 0, (int)flWidth, (int)flHeight, 0, 0, 0, 0, view.width, view.height );
		pRenderContext->PopRenderTargetAndViewport();
	}

	if ( pFlags[4] && pFlags[9] )
	{
		bool bScope = ShouldRenderScopePostProcess();

		if ( bScope )
		{
			float flHeight = view.height;
			int nWidth = view.width;
			float flSize = np_xbowscope_size.GetFloat() * flHeight;
			float flHalfSize = flSize * 0.5f;
			float flOffset[2];
			UTIL_StringToFloatArray( flOffset, 2, np_xbowscope_offset.GetString() );
			float flWidth = nWidth;
			int x = (int)( ( flWidth * 0.5f + flOffset[0] ) - flHalfSize );
			int y = (int)( ( flOffset[1] + 0.5f * flHeight ) - flHalfSize );

			pRenderContext->PushRenderTargetAndViewport( pRenderContext->GetRenderTarget() );
			pRenderContext->CopyRenderTargetToTextureEx( m_Texture48c, 0, NULL, NULL );
			pRenderContext->PopRenderTargetAndViewport();

			pRenderContext->PushRenderTargetAndViewport( m_Texture6f8 );
			pRenderContext->SetGodRayBackBuffer( m_Texture48c );
			pRenderContext->ClearColor4ub( 0, 0, 0, 0 );
			pRenderContext->CullMode( MATERIAL_CULLMODE_NONE );
			pRenderContext->ClearBuffers( true, false );
			pRenderContext->Bind( m_pMaterials704[0] );
			m_pMeshes49c[0]->Draw();
			pRenderContext->PopRenderTargetAndViewport();

			pRenderContext->PushRenderTargetAndViewport( m_Texture6fc );
			pRenderContext->DrawScreenSpaceRectangle( m_pMaterials704[2], 0, 0, m_nUnknown6e0[1], m_nUnknown6e0[2],
				0, 0, m_nUnknown6e0[1] - 1, m_nUnknown6e0[2] - 1, m_nUnknown6e0[1], m_nUnknown6e0[2] );
			pRenderContext->PopRenderTargetAndViewport();
			pRenderContext->PushRenderTargetAndViewport( m_Texture700 );
			pRenderContext->DrawScreenSpaceRectangle( m_pMaterials704[3], 0, 0, m_nUnknown6e0[1], m_nUnknown6e0[2],
				0, 0, m_nUnknown6e0[1] - 1, m_nUnknown6e0[2] - 1, m_nUnknown6e0[1], m_nUnknown6e0[2] );
			pRenderContext->CopyRenderTargetToTextureEx( m_Texture6f8, 0, NULL, NULL );
			pRenderContext->PopRenderTargetAndViewport();

			pRenderContext->PushRenderTargetAndViewport( m_Texture6fc );
			pRenderContext->DrawScreenSpaceRectangle( m_pMaterials704[2], 0, 0, m_nUnknown6e0[1], m_nUnknown6e0[2],
				0, 0, m_nUnknown6e0[1] - 1, m_nUnknown6e0[2] - 1, m_nUnknown6e0[1], m_nUnknown6e0[2] );
			pRenderContext->PopRenderTargetAndViewport();
			pRenderContext->PushRenderTargetAndViewport( m_Texture700 );
			pRenderContext->DrawScreenSpaceRectangle( m_pMaterials704[3], 0, 0, m_nUnknown6e0[1], m_nUnknown6e0[2],
				0, 0, m_nUnknown6e0[1] - 1, m_nUnknown6e0[2] - 1, m_nUnknown6e0[1], m_nUnknown6e0[2] );
			pRenderContext->PopRenderTargetAndViewport();

			g_NewRenderer.m_GBufferState.m_Light.m_vecLightShadowRect[0].Init( 0.0f, 0.0f, 0.0f, 0.0f );
			pRenderContext->SetGBufferState( g_NewRenderer.m_GBufferState );
			pRenderContext->PushRenderTargetAndViewport( pRenderContext->GetRenderTarget() );
			pRenderContext->SetGBufferTexDepth( m_Texture700 );
			pRenderContext->ClearColor4ub( 0, 0, 0, 0 );
			pRenderContext->CullMode( MATERIAL_CULLMODE_NONE );
			pRenderContext->ClearBuffers( false, false );
			pRenderContext->Bind( m_pMaterial484 );
			m_pMeshes49c[0]->Draw();
			pRenderContext->PopRenderTargetAndViewport();

			pRenderContext->PushRenderTargetAndViewport( pRenderContext->GetRenderTarget() );
			g_NewRenderer.m_GBufferState.m_Light.m_vecLightShadowRect[0].Init( x / flWidth, y / flHeight, flSize / flWidth, flSize / flHeight );
			pRenderContext->SetGBufferState( g_NewRenderer.m_GBufferState );
			pRenderContext->SetGodRayBackBuffer( m_Texture48c );
			pRenderContext->SetGodRayMask( m_Texture6f4 );
			pRenderContext->SetGodRayBlur( m_Texture6f0 );
			pRenderContext->Bind( m_pMaterials704[1] );
			m_pMeshes49c[0]->Draw();
			pRenderContext->PopRenderTargetAndViewport();

			pRenderContext->PushRenderTargetAndViewport( pRenderContext->GetRenderTarget(), x, y, (int)flSize, (int)flSize );
			pRenderContext->SetGBufferTexDepth( m_Texture6ec );
			pRenderContext->Bind( m_pMaterial488 );
			m_pMeshes49c[0]->Draw();
			pRenderContext->PopRenderTargetAndViewport();

			if ( pView )
				pView->SetScopePostProcessActive( true );
		}
		else
		{
			if ( pView )
				pView->SetScopePostProcessActive( false );
		}
	}

	pRenderContext->CullMode( MATERIAL_CULLMODE_CCW );

	s_Stats.End();
	if ( nr_fps_spam.GetInt() > 0 )
		DevMsg( " %s - ms : %g  Avg: %g \n", s_Stats.m_szName, s_Stats.m_flLast, s_Stats.m_flAvg );
}
