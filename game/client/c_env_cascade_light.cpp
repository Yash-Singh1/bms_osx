//========= Copyright  1996-2005, Valve Corporation, All rights reserved. ============//
//
// Purpose: Directional lighting with cascaded shadow mapping entity.
//
// $NoKeywords: $
//=============================================================================//
#include "cbase.h"
#include "recvproxy_color.h"

#include "c_env_cascade_light.h"

#include "engine/ivdebugoverlay.h"
#include "debugoverlay_shared.h"
#include "materialsystem/imaterialvar.h"
#include "materialsystem/itexture.h"
#include "view_shared.h"
#include "iviewrender.h"
#include "c_world.h"
#include "materialsystem/materialsystem_config.h"
#include "clienteffectprecachesystem.h"
#include "tier0/vprof.h"
#include "newrenderer.h"
#include <algorithm>

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

//#define CsmDbgMsg Msg
#define CsmDbgMsg(x)

#define MAX_CSM_CASCADES 3

ConVar cl_csm_enabled( "cl_csm_enabled", "1", FCVAR_ARCHIVE );
ConVar cl_csm_max_shadow_dist( "cl_csm_max_shadow_dist", "-1", 0, "" );
ConVar cl_csm_volume_update_rate( "cl_csm_volume_update_rate", "0.5", 0, "cl_csm_volume_update_rate in sec" );
ConVar cl_csm_volume_auto_mode_disabled( "cl_csm_volume_auto_mode_disabled", "1", FCVAR_HIDDEN, "cl_csm_volume_auto_mode_disabled" );
ConVar cl_csm_cascade_static_force_on( "cl_csm_cascade_static_force_on", "0", 0, "Force enable static cascade." );
ConVar cl_csm_cascade_static_cache_disable( "cl_csm_cascade_static_cache_disable", "0", 0, "Disables caching of static sun shadows" );
ConVar cl_csm_cascade_dynamic_clear_everyframe( "cl_csm_cascade_dynamic_clear_everyframe", "0", 0, "Disables caching of static sun shadows" );
ConVar cl_csm_cascade_static_ignore( "cl_csm_cascade_static_ignore", "0", 0, "Ignore static sun shadow cascade contibution to the total shadow factor" );
ConVar cl_csm_cascade_dynamic_ignore( "cl_csm_cascade_dynamic_ignore", "0", 0, "Ignore dynamic sun shadow cascade contibution to the total shadow factor" );
ConVar cl_csm_cascade_viewmodel_ignore( "cl_csm_cascade_viewmodel_ignore", "0", 0, "Ignore viewmodel sun shadow cascade contibution to the total shadow factor" );

ConVar cl_csm_capture_state( "cl_csm_capture_state", "0", 0, "0 - OFF  1 - dynamic csm state capture   2 - static cache capture " );
ConVar cl_csm_clear_captured_state( "cl_csm_clear_captured_state", "0", 0, "" );
ConVar cl_csm_debug_render_ztest( "cl_csm_debug_render_ztest", "1", 0, "" );
ConVar cl_csm_max_visible_dist( "cl_csm_max_visible_dist", "5000", 0, "" );
ConVar cl_csm_max_visible_dist_static( "cl_csm_max_visible_dist_static", "10000", 0, "" );
ConVar cl_csm_debug_vis_lo_range( "cl_csm_debug_vis_lo_range", ".35", 0, "" );
ConVar cl_csm_debug_vis_hi_range( "cl_csm_debug_vis_hi_range", "1.0", 0, "" );
ConVar cl_csm_use_forced_view_matrices( "cl_csm_use_forced_view_matrices", "1", 0, "" );
ConVar cl_csm_debug_2d( "cl_csm_debug_2d", "0", 0 );
ConVar cl_csm_debug_3d( "cl_csm_debug_3d", "0", 0 );
ConVar cl_csm_debug_culling( "cl_csm_debug_culling", "0", 0 );
ConVar cl_csm_debug_culling_cascade( "cl_csm_debug_culling_cascade", "-1", 0 );
ConVar cl_csm_print_culling_planes( "cl_csm_print_culling_planes", "0", 0 );
ConVar cl_csm_viz_numplanes( "cl_csm_viz_numplanes", "-1", 0, "" );
ConVar cl_csm_viz_polyhedron_quad_size( "cl_csm_viz_polyhedron_quad_size", "131072", 0, "" );

ConVar cl_csm_use_env_light_direction( "cl_csm_use_env_light_direction", "1", 0 );
ConVar cl_csm_rot_override( "cl_csm_rot_override", "0", 0 );

// Only used if cl_csm_rot_override is 1
ConVar cl_csm_rot_x( "cl_csm_rot_x", "50", 0 );
ConVar cl_csm_rot_y( "cl_csm_rot_y", "43", 0 );
ConVar cl_csm_rot_z( "cl_csm_rot_z", "0", 0 );

ConVar cl_csm_disable_culling( "cl_csm_disable_culling", "0", 0 );

ConVar cl_csm_shadows( "cl_csm_shadows", "1", 0 );
ConVar cl_csm_entity_shadows( "cl_csm_entity_shadows", "1", 0 );
ConVar cl_csm_static_prop_shadows( "cl_csm_static_prop_shadows", "1", 0 );
ConVar cl_csm_world_shadows( "cl_csm_world_shadows", "1", 0 );
ConVar cl_csm_sprite_shadows( "cl_csm_sprite_shadows", "1", 0 );
ConVar cl_csm_rope_shadows( "cl_csm_rope_shadows", "1", 0 );
ConVar cl_csm_translucent_shadows( "cl_csm_translucent_shadows", "1", 0 );
ConVar cl_csm_translucent_shadows_using_opaque_path( "cl_csm_translucent_shadows_using_opaque_path", "1", 0 );
ConVar cl_csm_ignore_disable_shadow_depth_rendering( "cl_csm_ignore_disable_shadow_depth_rendering", "0", 0 );
ConVar cl_csm_optimize_static_props( "cl_csm_optimize_static_props", "1", 0, "Enable/Disable optimal static prop rendering into CSM's (cull static props that make no visual contribution to shadows)" );

ConVar cl_csm_viewmodel_shadows( "cl_csm_viewmodel_shadows", "1", 0 );
ConVar cl_csm_viewmodel_max_shadow_dist( "cl_csm_viewmodel_max_shadow_dist", "21", 0 );
ConVar cl_csm_viewmodel_farz( "cl_csm_viewmodel_farz", "30", 0 );
ConVar cl_csm_viewmodel_max_visible_dist( "cl_csm_viewmodel_max_visible_dist", "1000", 0 );

ConVar cl_csm_slopescaledepthbias_c0( "cl_csm_slopescaledepthbias_c0", "2", 0 );
ConVar cl_csm_slopescaledepthbias_c1( "cl_csm_slopescaledepthbias_c1", "2", 0 );
ConVar cl_csm_slopescaledepthbias_c2( "cl_csm_slopescaledepthbias_c2", "4", 0 );
ConVar cl_csm_slopescaledepthbias_c3( "cl_csm_slopescaledepthbias_c3", "4", 0 );
ConVar cl_csm_slopescaledepthbias_static( "cl_csm_slopescaledepthbias_static", "4", 0 );

ConVar cl_csm_depthbias_c0( "cl_csm_depthbias_c0", "8.0", 0 );
ConVar cl_csm_depthbias_c1( "cl_csm_depthbias_c1", "4.0", 0 );
ConVar cl_csm_depthbias_c2( "cl_csm_depthbias_c2", "2.0", 0 );
ConVar cl_csm_depthbias_c3( "cl_csm_depthbias_c3", "1.0", 0 );
ConVar cl_csm_depthbias_static( "cl_csm_depthbias_static", ".0005", 0 );

ConVar cl_csm_viewmodel_slopescaledepthbias( "cl_csm_viewmodel_slopescaledepthbias", "1.375", 0 );
ConVar cl_csm_viewmodel_depthbias( "cl_csm_viewmodel_depthbias", "1.0", 0 );

ConVar cl_csm_hack_proj_matrices_for_cull_debugging( "cl_csm_hack_proj_matrices_for_cull_debugging", "0", 0 );

ConVar cl_csm_xlat_continuity( "cl_csm_xlat_continuity", "1", 0 );

ConVar cl_csm_force_no_csm_in_reflections( "cl_csm_force_no_csm_in_reflections", "0", 0 );
ConVar cl_csm_force_no_csm_in_refractions( "cl_csm_force_no_csm_in_refractions", "0", 0 );

ConVar cl_csm_cull_small_prop_threshold_volume( "cl_csm_cull_small_prop_threshold_volume", "2000.0f ", 0 );

ConVar cl_csm_qualitymode( "cl_csm_qualitymode", "3", FCVAR_ARCHIVE, "0: Potato 1: Low 2: High 3: VeryHigh 4: Insane", true, 0.0f, true, 4.0f );
ConVar cl_csm_memoryusage( "cl_csm_memoryusage", "1", FCVAR_ARCHIVE, "0: Low 1: Medium 2: High", true, 0.0f, true, 2.0f );
ConVar cl_csm_deferred( "cl_csm_deferred", "1", 0, "" );
ConVar cl_csm_shadow_color( "cl_csm_shadow_color", "247 219 168", 0, "" );
ConVar cl_csm_shadow_color_intensity( "cl_csm_shadow_color_intensity", "1.568627450980392", 0, "" );
ConVar cl_csm_shadow_color_GAMMA( "cl_csm_shadow_color_GAMMA", "1", 0, "" );
ConVar cl_csm_convar_override( "cl_csm_convar_override", "0", FCVAR_CHEAT, "" );
ConVar cl_csm_softshadow_override( "cl_csm_softshadow_override", "0", FCVAR_CHEAT, "" );

CLIENTEFFECT_REGISTER_BEGIN( CSMPrecache )
CLIENTEFFECT_MATERIAL( "debug/debugshadowbuffer" )
CLIENTEFFECT_MATERIAL( "debug/debugscreenspacewireframe" )
CLIENTEFFECT_MATERIAL( "dev/csmshadowbuffer" )
CLIENTEFFECT_REGISTER_END()

void CC_CSM_Status( const CCommand& args );
static ConCommand cl_csm_status("cl_csm_status", CC_CSM_Status, "Usage:\n   cl_csm_status\n", 0);

CCascadeLightManager g_CascadeLightManager;

IMPLEMENT_CLIENTCLASS_DT(C_CascadeLight, DT_CascadeLight, CCascadeLight)
	RecvPropVector(RECVINFO(m_shadowDirection)),
	RecvPropVector(RECVINFO(m_envLightShadowDirection)),
	RecvPropBool(RECVINFO(m_bEnabled)),
	RecvPropBool(RECVINFO(m_bUseLightEnvAngles)),
	RecvPropInt(RECVINFO(m_LightColor), 0, RecvProxy_Int32ToColor32),
	RecvPropInt(RECVINFO(m_LightColorScale), 0, RecvProxy_Int32ToInt32 ),
	RecvPropFloat(RECVINFO(m_flMaxShadowDist) ),
	RecvPropFloat(RECVINFO(m_fLightRadius1) ),
	RecvPropFloat(RECVINFO(m_fLightRadius2) ),
	RecvPropFloat(RECVINFO(m_fLightRadius3) ),
	RecvPropFloat(RECVINFO(m_fDepthbias1) ),
	RecvPropFloat(RECVINFO(m_fDepthbias2) ),
	RecvPropFloat(RECVINFO(m_fDepthbias3) ),
	RecvPropFloat(RECVINFO(m_fSlopescaledepthbias1) ),
	RecvPropFloat(RECVINFO(m_fSlopescaledepthbias2) ),
	RecvPropFloat(RECVINFO(m_fSlopescaledepthbias3) ),
	RecvPropFloat(RECVINFO(m_fViewModelDepthbias) ),
	RecvPropFloat(RECVINFO(m_fViewModelSlopescaledepthbias) ),
	RecvPropBool(RECVINFO(m_bBoundsReady) ),
	RecvPropVector(RECVINFO(m_vecBounds_Min) ),
	RecvPropVector(RECVINFO(m_vecBounds_Max) ),
	RecvPropBool(RECVINFO(m_bStaticCacheDirty) ),
	RecvPropVector(RECVINFO(m_vecSceneBounds_Min) ),
	RecvPropVector(RECVINFO(m_vecSceneBounds_Max) ),
	RecvPropBool(RECVINFO(m_bCSMVolumeManualMode) ),
	RecvPropBool(RECVINFO(m_bXenMap) ),
END_RECV_TABLE()

LINK_ENTITY_TO_CLASS(env_cascade_light, C_CascadeLight);

C_CascadeLight *C_CascadeLight::m_pCascadeLight;

C_CascadeLight::C_CascadeLight() : 
	C_BaseEntity(),
	m_shadowDirection( 0, 0, -1 ),
	m_envLightShadowDirection( 0, 0, -1 ),
	m_bEnabled( false ),
	m_bUseLightEnvAngles( true ),
	m_flMaxShadowDist( 400.0f ),
	m_bBoundsReady( false )
{
	CsmDbgMsg( "C_CascadeLight::C_CascadeLight\n" );
	
	m_LightColor.r = 255;
	m_LightColor.g = 255;
	m_LightColor.b = 255;
	m_LightColor.a = 255;
	m_LightColorScale = 255;

	m_fLightRadius1 = 0.001f;
	m_fLightRadius2 = 0.001f;
	m_fLightRadius3 = 0.001f;
	m_fDepthbias1 = 0.00025f;
	m_fDepthbias2 = 0.00005f;
	m_fDepthbias3 = 0.00005f;
	m_fSlopescaledepthbias1 = 2.0f;
	m_fSlopescaledepthbias2 = 2.0f;
	m_fSlopescaledepthbias3 = 2.0f;
	m_fViewModelDepthbias = 0.000009f;
	m_fViewModelSlopescaledepthbias = 0.9f;
	m_vecBounds_Min.Init( FLT_MAX, FLT_MAX, FLT_MAX );
	m_vecBounds_Max.Init( -FLT_MAX, -FLT_MAX, -FLT_MAX );
	m_bStaticCacheDirty = true;
	m_vecSceneBounds_Min.Init( FLT_MAX, FLT_MAX, FLT_MAX );
	m_vecSceneBounds_Max.Init( -FLT_MAX, -FLT_MAX, -FLT_MAX );
	m_bCSMVolumeManualMode = false;
	m_bXenMap = false;
}

C_CascadeLight::~C_CascadeLight()
{
	CsmDbgMsg( "C_CascadeLight::~C_CascadeLight\n" );
}

void C_CascadeLight::Spawn()
{
	CsmDbgMsg( "C_CascadeLight::Spawn\n" );

	BaseClass::Spawn();

	SetNextClientThink( CLIENT_THINK_ALWAYS );

	m_pCascadeLight = this;
}

void C_CascadeLight::Release()
{
	CsmDbgMsg( "C_CascadeLight::Release\n" );

	m_pCascadeLight = NULL;

	BaseClass::Release();
}

bool C_CascadeLight::ShouldDraw()
{
	return false;
}

void C_CascadeLight::ClientThink()
{
	VPROF("C_CascadeLight::ClientThink");

	BaseClass::ClientThink();
}

// 4 cascades plus 1 for the scene frustum itself
static Vector g_vCascadeFrustumColors[ 4 + 1 ] =
{
	Vector( 0, 1, 0 ),
	Vector( 0, 0, 1 ),
	Vector( 0, 1, 1 ),
	Vector( 1, 0, 0 ),
	Vector( .85f, .85f, .2f )
};

void CCascadeLightManager::RotXPlusDown( const CCommand &args ) { g_CascadeLightManager.m_flRotX[0] = 1.0f; }
void CCascadeLightManager::RotXPlusUp( const CCommand &args ) { g_CascadeLightManager.m_flRotX[0] = 0.0f; }
void CCascadeLightManager::RotXNegDown( const CCommand &args ) { g_CascadeLightManager.m_flRotX[1] = -1.0f; }
void CCascadeLightManager::RotXNegUp( const CCommand &args ) { g_CascadeLightManager.m_flRotX[1] = 0.0f; }
void CCascadeLightManager::RotYPlusDown( const CCommand &args ) { g_CascadeLightManager.m_flRotY[0] = 1.0f; }
void CCascadeLightManager::RotYPlusUp( const CCommand &args ) { g_CascadeLightManager.m_flRotY[0] = 0.0f; }
void CCascadeLightManager::RotYNegDown( const CCommand &args ) { g_CascadeLightManager.m_flRotY[1] = -1.0f; }
void CCascadeLightManager::RotYNegUp( const CCommand &args ) { g_CascadeLightManager.m_flRotY[1] = 0.0f; }

static ConCommand start_csm_rot_x_plus( "+csm_rot_x_plus", CCascadeLightManager::RotXPlusDown);
static ConCommand end_csm_rot_x_plus( "-csm_rot_x_plus", CCascadeLightManager::RotXPlusUp);
static ConCommand start_csm_rot_x_neg( "+csm_rot_x_neg", CCascadeLightManager::RotXNegDown);
static ConCommand end_csm_rot_x_neg( "-csm_rot_x_neg", CCascadeLightManager::RotXNegUp);
static ConCommand start_csm_rot_y_plus( "+csm_rot_y_plus", CCascadeLightManager::RotYPlusDown);
static ConCommand end_csm_rot_y_plus( "-csm_rot_y_plus", CCascadeLightManager::RotYPlusUp);
static ConCommand start_csm_rot_y_neg( "+csm_rot_y_neg", CCascadeLightManager::RotYNegDown);
static ConCommand end_csm_rot_y_neg( "-csm_rot_y_neg", CCascadeLightManager::RotYNegUp);

static void DebugRenderWireframeFrustum3D( const VMatrix &xform, const Vector &color, bool bDepthTest = false )
{
	for ( uint i = 0; i < CCSMFrustumDefinition::NUM_FRUSTUM_LINES; ++i )
	{
		Vector4D s, e;

		xform.V4Mul( CCSMFrustumDefinition::g_vProjFrustumVerts[ CCSMFrustumDefinition::g_nFrustumLineVertIndices[ i * 2 + 0 ] ], s );
		xform.V4Mul( CCSMFrustumDefinition::g_vProjFrustumVerts[ CCSMFrustumDefinition::g_nFrustumLineVertIndices[ i * 2 + 1 ] ], e );

		s *= ( 1.0f / s.w );
		e *= ( 1.0f / e.w );

		NDebugOverlay::Line( Vector( s.x, s.y, s.z ), Vector( e.x, e.y, e.z ), (int)(color.x * 255.0f), (int)(color.y * 255.0f), (int)(color.z * 255.0f), !bDepthTest, NDEBUG_PERSIST_TILL_NEXT_SERVER );
	}
}

static void Add3DLineOverlay( const Vector &s, const Vector &e, const Vector &color, bool bDepthTest )
{
	NDebugOverlay::Line( s, e, (int)(color.x * 255.0f), (int)(color.y * 255.0f), (int)(color.z * 255.0f), !bDepthTest, NDEBUG_PERSIST_TILL_NEXT_SERVER );
}

#if defined(_X360)
template <class T> void _swap ( T& a, T& b )
{
	T c(a); a=b; b=c;
}
#endif

static void DebugRenderConvexPolyhedron( const Vector4D *pPlanes, uint nNumPlanes, const Vector &color, bool zTest )
{
#ifdef _DEBUG
	for ( uint nPlaneIndex = 0; nPlaneIndex < nNumPlanes; ++nPlaneIndex )
	{
		float l = pPlanes[nPlaneIndex].x*pPlanes[nPlaneIndex].x + pPlanes[nPlaneIndex].y*pPlanes[nPlaneIndex].y + pPlanes[nPlaneIndex].z*pPlanes[nPlaneIndex].z;
		l = sqrt( l );
		Assert( (fabs( l ) - 1.0f) < .00125f );
	}
#endif

	uint nLastPlane = cl_csm_viz_numplanes.GetInt();
	if ( nLastPlane < 0 )
		nLastPlane = nNumPlanes;
	nLastPlane = MIN( nLastPlane, nNumPlanes );

	const float Q = cl_csm_viz_polyhedron_quad_size.GetFloat();

	for ( uint nPlaneIndex = 0; nPlaneIndex < nLastPlane; ++nPlaneIndex )
	{
		Vector4D plane( pPlanes[nPlaneIndex] );
				
		Vector vNormal( plane.x, plane.y, plane.z );
		float flDist = -plane.w;

		Vector vOrigin( vNormal * flDist );
		
		uint nMinorAxis = 0;
		float flMag = fabs( vNormal.x );
		if ( fabs( vNormal.y ) < flMag ) { flMag = fabs( vNormal.y ); nMinorAxis = 1; }
		if ( fabs( vNormal.z ) < flMag ) { flMag = fabs( vNormal.z ); nMinorAxis = 2; }

		Vector vU( 0.0f, 0.0f, 0.0f );
		vU.Base()[nMinorAxis] = 1.0f;

		float flDirAlong = vU.Dot( vNormal );
		
		vU -= flDirAlong * vNormal;
		vU.NormalizeInPlace();

		Vector vV( vNormal.Cross( vU ) );
		vV.NormalizeInPlace();
						
		double verts[2][64][3];
		
		verts[0][0][0] = vOrigin.x - vU.x * Q - vV.x * Q;
		verts[0][0][1] = vOrigin.y - vU.y * Q - vV.y * Q;
		verts[0][0][2] = vOrigin.z - vU.z * Q - vV.z * Q;

		verts[0][1][0] = vOrigin.x + vU.x * Q - vV.x * Q;
		verts[0][1][1] = vOrigin.y + vU.y * Q - vV.y * Q;
		verts[0][1][2] = vOrigin.z + vU.z * Q - vV.z * Q;

		verts[0][2][0] = vOrigin.x + vU.x * Q + vV.x * Q;
		verts[0][2][1] = vOrigin.y + vU.y * Q + vV.y * Q;
		verts[0][2][2] = vOrigin.z + vU.z * Q + vV.z * Q;

		verts[0][3][0] = vOrigin.x - vU.x * Q + vV.x * Q;
		verts[0][3][1] = vOrigin.y - vU.y * Q + vV.y * Q;
		verts[0][3][2] = vOrigin.z - vU.z * Q + vV.z * Q;
				
		uint nVerts = 4;
		double *pSrcVerts = &verts[0][0][0];
		double *pDstVerts = &verts[1][0][0];

		for ( uint nClipPlaneIndex = 0; nClipPlaneIndex < nLastPlane; ++nClipPlaneIndex )
		{
			if ( nPlaneIndex == nClipPlaneIndex )
				continue;

			Vector4D clipPlane( pPlanes[nClipPlaneIndex] );

			double vClipNormal[3] = { clipPlane.x, clipPlane.y, clipPlane.z };
			double flClipDist = -clipPlane.w;

			int nClipped = ClipPolyToPlane_Precise( pSrcVerts, nVerts, pDstVerts, vClipNormal, flClipDist, .000000125f );
			
			nVerts = nClipped;
#if defined(_X360)
			_swap( pSrcVerts, pDstVerts );
#else
			std::swap( pDstVerts, pSrcVerts );
#endif
			if ( nVerts < 3 )
				break;
		}

		if ( nVerts >= 3 )
		{
			Vector vAvg( 0.0f, 0.0f, 0.0f );
			for ( uint i = 0; i < nVerts; ++i )
			{
				const uint j = ( i + 1 ) % nVerts;
				Vector s( pSrcVerts[i*3+0], pSrcVerts[i*3+1], pSrcVerts[i*3+2] );
				Vector e( pSrcVerts[j*3+0], pSrcVerts[j*3+1], pSrcVerts[j*3+2] );
				
				Add3DLineOverlay( s, e, color, zTest );
				vAvg += s;
			}

			vAvg /= nVerts;

			Vector2D vLo( 1e+10f, 1e+10f );
			Vector2D vHi( -1e+10f, -1e+10f );
			for ( uint i = 0; i < nVerts; ++i )
			{
				Vector p( pSrcVerts[i*3+0], pSrcVerts[i*3+1], pSrcVerts[i*3+2] );

				p -= vAvg;
				Vector2D p2D( p.Dot( vU ),  p.Dot( vV ) );
				
				vLo = vLo.Min( p2D );
				vHi = vHi.Max( p2D );
			}

			float L = 75.0f;
			Add3DLineOverlay( vAvg, vAvg + vNormal * L, Vector( .1f, .1f, 1.0f ), true );
			Add3DLineOverlay( vAvg, vAvg + vU * L, Vector( 1.0f, .1f, .1f ), true );
			Add3DLineOverlay( vAvg, vAvg + vV * L, Vector( 0.1f, 1.0f, .1f ), true );

			float flXD = ( vHi.x - vLo.x ) / 24.0f;
			float flYD = ( vHi.y - vLo.y ) / 24.0f;

			for ( float flX = vLo.x; flX < vHi.x; flX += flXD )
			{
				for ( float flY = vLo.y; flY < vHi.y; flY += flYD )
				{
					Vector p( vAvg + vU * flX + vV * flY );

					uint i;
					for ( i = 0; i < nLastPlane; ++i )
					{
						if ( i == nPlaneIndex )
							continue;
						float flDist = pPlanes[i].x * p.x + pPlanes[i].y * p.y + pPlanes[i].z * p.z + pPlanes[i].w;
						if ( flDist < -.25f )
							break;
					}
					if ( i == nLastPlane )
					{
						Add3DLineOverlay( p, p + vNormal * 4.0f, Vector( .1f, .1f, 1.0f ), true );
					}
				}
			}
		}
	}

}

static void	ScreenText( int x, int y, int r, int g, int b, int a, const char *text, ...)
{
	char buf[256];
	va_list args;
	va_start( args, text );
	V_vsnprintf( buf, sizeof( buf ), text, args );
	va_end( args );

	const float flTextColWidth = 0.0044f; // 227
	const float flTextRowHeight = 0.0083f; // 120		
	NDebugOverlay::ScreenText( x * flTextColWidth, y * flTextRowHeight, buf, r, g, b, a, NDEBUG_PERSIST_TILL_NEXT_SERVER );
}

CDebugPrimRenderer2D::CDebugPrimRenderer2D()
{
	m_debugLines.EnsureCapacity( 128 );
}

void CDebugPrimRenderer2D::Clear()
{
	m_debugLines.SetCount( 0 );
}

void CDebugPrimRenderer2D::AddNormalizedLine2D( float sx, float sy, float ex, float ey, uint r, uint g, uint b )
{
	int nIndex = m_debugLines.AddToTail();
	m_debugLines[nIndex].m_EndPoints[0].Init( sx, sy );
	m_debugLines[nIndex].m_EndPoints[1].Init( ex, ey );
	m_debugLines[nIndex].m_nColor[0] = r; 
	m_debugLines[nIndex].m_nColor[1] = g;	
	m_debugLines[nIndex].m_nColor[2] = b; 
	m_debugLines[nIndex].m_nColor[3] = 255;
}

void CDebugPrimRenderer2D::AddScreenspaceLine2D( float sx, float sy, float ex, float ey, uint r, uint g, uint b )
{
	int nBackBufWidth, nBackBufHeight;
	materials->GetBackBufferDimensions( nBackBufWidth, nBackBufHeight );
	float flInvBackBufWidth = 1.0f / nBackBufWidth, flInvBackBufHeight = 1.0f / nBackBufHeight;

	int nIndex = m_debugLines.AddToTail();
	m_debugLines[nIndex].m_EndPoints[0].Init( sx * flInvBackBufWidth, sy * flInvBackBufHeight );
	m_debugLines[nIndex].m_EndPoints[1].Init( ex * flInvBackBufWidth, ey * flInvBackBufHeight );
	m_debugLines[nIndex].m_nColor[0] = r; 
	m_debugLines[nIndex].m_nColor[1] = g;	
	m_debugLines[nIndex].m_nColor[2] = b; 
	m_debugLines[nIndex].m_nColor[3] = 255;
}

void CDebugPrimRenderer2D::AddScreenspaceRect2D( float sx, float sy, float ex, float ey, uint r, uint g, uint b )
{
	AddScreenspaceLine2D( sx, sy, ex, sy, r, g, b );
	AddScreenspaceLine2D( ex, sy, ex, ey, r, g, b );
	AddScreenspaceLine2D( ex, ey, sx, ey, r, g, b );
	AddScreenspaceLine2D( sx, ey, sx, sy, r, g, b );
}

void CDebugPrimRenderer2D::AddScreenspaceLineList2D( uint nCount, const Vector2D *pVerts, const VertexColor_t &color )
{
	int nBackBufWidth, nBackBufHeight;
	materials->GetBackBufferDimensions( nBackBufWidth, nBackBufHeight );
	float flInvBackBufWidth = 1.0f / nBackBufWidth, flInvBackBufHeight = 1.0f / nBackBufHeight;

	for ( uint i = 0; i < nCount; ++i )
	{
		int nIndex = m_debugLines.AddToTail();
		m_debugLines[nIndex].m_EndPoints[0].Init( pVerts[0].x * flInvBackBufWidth, pVerts[0].y * flInvBackBufHeight );
		m_debugLines[nIndex].m_EndPoints[1].Init( pVerts[1].x * flInvBackBufWidth, pVerts[1].y * flInvBackBufHeight );
		m_debugLines[nIndex].m_nColor[0] = color.r;
		m_debugLines[nIndex].m_nColor[1] = color.g;
		m_debugLines[nIndex].m_nColor[2] = color.b; 
		m_debugLines[nIndex].m_nColor[3] = 255;

		pVerts += 2;
	}
}

void CDebugPrimRenderer2D::RenderScreenspaceDepthTexture( float sx, float sy, float ex, float ey, float su, float sv, float eu, float ev, CTextureReference &depthTex, float zLo, float zHi )
{
	int nBackBufWidth, nBackBufHeight;
	materials->GetBackBufferDimensions( nBackBufWidth, nBackBufHeight );
	float flInvBackBufWidth = 1.0f / nBackBufWidth, flInvBackBufHeight = 1.0f / nBackBufHeight;

	sx *= flInvBackBufWidth;
	sy *= flInvBackBufHeight;
	ex *= flInvBackBufWidth;
	ey *= flInvBackBufHeight;

	const float xl = -1.0f;
	const float yl = 1.0f; 
	const float xh = 1.0f; 
	const float yh = -1.0f;

	IMaterial *pMaterial = materials->FindMaterial( "debug/debugshadowbuffer", TEXTURE_GROUP_OTHER, true );
	if ( !pMaterial ) 
		return;
			
	float flInvZRange = 1.0f / ( zHi - zLo );

	static unsigned int nC0XCache = 0;
	IMaterialVar *c0_x = pMaterial->FindVarFast( "$c0_x", &nC0XCache );
	c0_x->SetFloatValue( flInvZRange );	

	static unsigned int nC0YCache = 0;
	IMaterialVar *c0_y = pMaterial->FindVarFast( "$c0_y", &nC0YCache );
	c0_y->SetFloatValue( -zLo * flInvZRange );

	static unsigned int nC0ZCache = 0;
	IMaterialVar *c0_z = pMaterial->FindVarFast( "$c0_z", &nC0ZCache );
	c0_z->SetFloatValue( 0.0f );

	static unsigned int nBaseTextureCache = 0;
	IMaterialVar *pMatVar = pMaterial->FindVarFast( "$basetexture", &nBaseTextureCache );
	if ( pMatVar )
	{
		if ( pMatVar->GetTextureValue() != depthTex )
		{
			pMatVar->SetTextureValue( depthTex );
		}
	}

	CMatRenderContextPtr pRenderContext( materials );
	pRenderContext->Bind( pMaterial );
	IMesh* pMesh = pRenderContext->GetDynamicMesh( true );

	CMeshBuilder meshBuilder;
	meshBuilder.Begin( pMesh, MATERIAL_QUADS, 1 );

	meshBuilder.Position3f( Lerp( sx, xl, xh ), Lerp( sy, yl, yh ), 0.0f );
	meshBuilder.TexCoord2f( 0, su, sv );
	meshBuilder.Color4ub( 255, 255, 255, 255);
	meshBuilder.AdvanceVertex();

	meshBuilder.Position3f( Lerp( ex, xl, xh ), Lerp( sy, yl, yh ), 0.0f );
	meshBuilder.TexCoord2f( 0, eu, sv );
	meshBuilder.Color4ub( 255, 255, 255, 255);
	meshBuilder.AdvanceVertex();

	meshBuilder.Position3f( Lerp( ex, xl, xh ), Lerp( ey, yl, yh ), 0.0f );
	meshBuilder.TexCoord2f( 0, eu, ev );
	meshBuilder.Color4ub( 255, 255, 255, 255);
	meshBuilder.AdvanceVertex();

	meshBuilder.Position3f( Lerp( sx, xl, xh ), Lerp( ey, yl, yh ), 0.0f );
	meshBuilder.TexCoord2f( 0, su, ev );
	meshBuilder.Color4ub( 255, 255, 255, 255);
	meshBuilder.AdvanceVertex();

	meshBuilder.End();
	pMesh->Draw();
}

void CDebugPrimRenderer2D::Render2D( )
{
	if ( m_debugLines.Count() )
	{
		RenderDebugLines2D( m_debugLines.Count(), &m_debugLines[0] );
	}
}

void CDebugPrimRenderer2D::RenderDebugLines2D( uint nNumLines, const CDebugLine *pLines )
{
	if ( !nNumLines )
		return;

	const float xl = -1.0f;
	const float yl = 1.0f;
	const float xh = 1.0f;
	const float yh = -1.0f;
		
	IMaterial *pMaterial = materials->FindMaterial( "debug/debugscreenspacewireframe", TEXTURE_GROUP_OTHER, true );
	if ( !pMaterial ) 
		return;

	static unsigned int nC0XCache = 0;
	IMaterialVar *c0_x = pMaterial->FindVarFast( "$c0_x", &nC0XCache );
	if ( c0_x )
		c0_x->SetFloatValue( 1.0f );	

	static unsigned int nC0YCache = 0;
	IMaterialVar *c0_y = pMaterial->FindVarFast( "$c0_y", &nC0YCache );
	if ( c0_y )
		c0_y->SetFloatValue( 1.0f );

	static unsigned int nC0ZCache = 0;
	IMaterialVar *c0_z = pMaterial->FindVarFast( "$c0_z", &nC0ZCache );
	if ( c0_z )
		c0_z->SetFloatValue( 1.0f );

	CMatRenderContextPtr pRenderContext( materials );
	pRenderContext->Bind( pMaterial );
	IMesh* pMesh = pRenderContext->GetDynamicMesh( true );

	CMeshBuilder meshBuilder;
	meshBuilder.Begin( pMesh, MATERIAL_LINES, nNumLines );

	for ( uint i = 0; i < nNumLines; ++i )
	{
		const CDebugLine &debugLine = pLines[i];

		meshBuilder.Position3f( Lerp( debugLine.m_EndPoints[0].x, xl, xh ), Lerp( debugLine.m_EndPoints[0].y, yl, yh ), 0.0f );
		meshBuilder.Color4ub( debugLine.m_nColor[0], debugLine.m_nColor[1], debugLine.m_nColor[2], 255 );
		meshBuilder.AdvanceVertex();

		meshBuilder.Position3f( Lerp( debugLine.m_EndPoints[1].x, xl, xh ), Lerp( debugLine.m_EndPoints[1].y, yl, yh ), 0.0f );
		meshBuilder.Color4ub( debugLine.m_nColor[0], debugLine.m_nColor[1], debugLine.m_nColor[2], 255 );
		meshBuilder.AdvanceVertex();
	}

	meshBuilder.End();
	pMesh->Draw();
}

void CDebugPrimRenderer2D::AddScreenspaceWireframeFrustum2D( const VMatrix &xform, const VertexColor_t &color, bool bShowAxes )
{
	Vector2D points[ CCSMFrustumDefinition::NUM_FRUSTUM_LINES * 2 ];
	Vector2D *pDstPoint = points;

	for ( uint i = 0; i < CCSMFrustumDefinition::NUM_FRUSTUM_LINES; ++i )
	{
		Vector4D s, e;

		xform.V4Mul( CCSMFrustumDefinition::g_vProjFrustumVerts[ CCSMFrustumDefinition::g_nFrustumLineVertIndices[ i * 2 + 0 ] ], s );
		xform.V4Mul( CCSMFrustumDefinition::g_vProjFrustumVerts[ CCSMFrustumDefinition::g_nFrustumLineVertIndices[ i * 2 + 1 ] ], e );

		s *= ( 1.0f / s.w );
		e *= ( 1.0f / e.w );

		pDstPoint[0].Init( s.x, s.y ); 
		pDstPoint[1].Init( e.x, e.y );
		pDstPoint += 2;
	}

	AddScreenspaceLineList2D( CCSMFrustumDefinition::NUM_FRUSTUM_LINES, points, color );

	if ( bShowAxes )
	{
		Vector4D s, e;
		xform.V4Mul( Vector4D( 0.0f, 0.0f, 0.0f, 1.0f ), s );
		xform.V4Mul( Vector4D( 0.0f, 0.0f, 0.95f, 1.0f ), e );
		s *= ( 1.0f / s.w );
		e *= ( 1.0f / e.w );
		points[0].Init( s.x, s.y ); 
		points[1].Init( e.x, e.y );
		AddScreenspaceLineList2D( 1, points, VertexColor_t( 20, 20, 255, 255 ) );

		xform.V4Mul( Vector4D( 0.0f, 0.0f, 0.0f, 1.0f ), s );
		xform.V4Mul( Vector4D( 0.0f, 15.0f, 0.0f, 1.0f ), e );
		s *= ( 1.0f / s.w );
		e *= ( 1.0f / e.w );
		points[0].Init( s.x, s.y ); 
		points[1].Init( e.x, e.y );
		AddScreenspaceLineList2D( 1, points, VertexColor_t( 20, 255, 20, 255 ) );

		xform.V4Mul( Vector4D( 0.0f, 0.0f, 0.0f, 1.0f ), s );
		xform.V4Mul( Vector4D( 15.0f, 0.0f, 0.0f, 1.0f ), e );
		s *= ( 1.0f / s.w );
		e *= ( 1.0f / e.w );
		points[0].Init( s.x, s.y ); 
		points[1].Init( e.x, e.y );
		AddScreenspaceLineList2D( 1, points, VertexColor_t( 255, 20, 20, 255 ) );
	}
}

// TODO: Break CCascadeLightManager out to a separate file?

#if defined( _X360 )
	#define CSM_DEFAULT_DEPTH_TEXTURE_RESOLUTION 704*2
#elif defined( _PS3 )
	#define CSM_DEFAULT_DEPTH_TEXTURE_RESOLUTION 640*2
#else
	// Important note: On PC, this depth texture resolution (or the inverse of it) is effectively hardcoded into the filter kernels sample offsets. Don't change it unless you fix this dependency.
	#define CSM_DEFAULT_DEPTH_TEXTURE_RESOLUTION 1024*2
	#define CSM_FALLBACK_DEPTH_TEXTURE_RESOLUTION 768*2
	#define CSM_FALLBACK2_DEPTH_TEXTURE_RESOLUTION 640*2
#endif

CCascadeLightManager::CCascadeLightManager() :
	m_bRenderTargetsAllocated( false ),
	m_nDepthTextureResolution( CSM_DEFAULT_DEPTH_TEXTURE_RESOLUTION ),
	m_nUnknown10( 0 ),
	m_bCSMIsActive( false ),
	m_bStateIsValid( false ),
	m_nCurRenderTargetQualityMode( CSMQUALITY_HIGH )
{
	V_memset( &m_flRotX, 0, sizeof( m_flRotX ) );
	V_memset( &m_flRotY, 0, sizeof( m_flRotY ) );
		
	m_curState.m_CSMParallelSplit.Init( 2, MAX_SUN_LIGHT_SHADOW_CASCADE_SIZE, false );
	m_curViewModelState.m_CSMParallelSplit.Init( 2, MAX_SUN_LIGHT_SHADOW_CASCADE_SIZE, false );
	m_staticState.m_CSMParallelSplit.Init( 2, 1, true );

#ifdef _MSC_VER
	for ( int i = 0; i < ARRAYSIZE( m_pMaterials ); i++ )
	{
		m_pMaterials[i] = NULL;
	}
#else
	V_memset( m_pMaterials, 0, sizeof( m_pMaterials ) );
#endif
	m_bUnknown992e = false;
	m_nFramesSinceLevelInit = 0;
	m_bStaticCacheDirty = false;
	m_nUnknown9938 = 0;
	m_bUnknown993c = false;
	m_bUnknown993d = false;
}

CCascadeLightManager::~CCascadeLightManager()
{
}

#ifdef OSX

// CS:GO used FCVAR_RELEASE so this override survived cvar culling. BMS has no
// FCVAR_RELEASE and does not cull by that bit; FCVAR_NONE keeps the same shipped
// availability. FCVAR_CHEAT would hide the override behind sv_cheats.
#ifndef FCVAR_RELEASE
#define FCVAR_RELEASE FCVAR_NONE
#endif

static ConVar mat_osx_force_csm_enabled( "mat_osx_force_csm_enabled", "0", FCVAR_RELEASE );

static bool OSX_HardwareGoodEnoughForCSMs()
{
	if ( IsPlatformOSX() )
	{
		// Historically, CS:GO did not have CSMs or multicore rendering on Mac. Both features are
		// available on Mac post the Sep 2014 Linux port integration, but multicore is not enough
		// to absorb the perf hit of CSMs on low end Macs. This function identifies the Macs on
		// which we do not want to enable CSMs, those that satisfy the following properties:
		// 1. lowend GPU identified in CShaderDeviceMgrBase::ReadHardwareCaps by setting 
		//    the convar mat_osx_csm_enabled to false;
		// 2. CPU has four or less logical processors (and less than 2.6GHz recorded clock speed)

		if ( mat_osx_force_csm_enabled.GetBool() )
		{
			return true;
		}

		bool bGoodEnough = true;

		// Check GPU
		static ConVarRef mat_osx_csm_enabled( "mat_osx_csm_enabled" );
		if ( !mat_osx_csm_enabled.GetBool() )
		{
			// GPU not good enough
			//printf("CSM: GPU matched string \"%s\", not good enough\n");
			bGoodEnough = false;
		}

		// Check CPU
		CPUInformation const& cpuInfo = *GetCPUInformation();

		//printf( "CSM: CPU has %d logical processors\n", cpuInfo.m_nLogicalProcessors );

		if ( cpuInfo.m_nLogicalProcessors <= 4 )
		{
			// allow if clock speed is >= 2.6GHz, observing the list of Mac CPU's since Jan '08, this will now enable CSM's
			// on most Mac Pro's and iMacs (those that have the ability for GPU's to pass the test above, but would have been excluded due to logical processor count).
			if ( ( (double)cpuInfo.m_Speed / 1000000000.0 ) < 2.6 )
			{
				//printf("CSM: CPU cores not enough\n");
				bGoodEnough = false;
			}
		}

		return bGoodEnough;
	}
	else
	{
		// Platform other than OSX
		Assert( 0 );
		return true;
	}
}

#endif

void CCascadeLightManager::ShutdownRenderTargets()
{
	CsmDbgMsg( "C_CascadeLight::ShutdownRenderTargets\n" );

	DeinitRenderTargets();
}

void CCascadeLightManager::LevelInitPreEntity()
{
	CsmDbgMsg( "C_CascadeLight::LevelInitPreEntity\n" );
}

void CCascadeLightManager::LevelInitPostEntity()
{
	CsmDbgMsg( "C_CascadeLight::LevelInitPostEntity\n" );

	m_nFramesSinceLevelInit = 0;
	m_bStaticCacheDirty = true;
}

void CCascadeLightManager::OnRestore()
{
	m_nFramesSinceLevelInit = 0;
	m_bStaticCacheDirty = true;
}

void CCascadeLightManager::LevelShutdownPreEntity()
{
	CsmDbgMsg( "C_CascadeLight::LevelShutdownPreEntity\n" );
}

void CCascadeLightManager::LevelShutdownPostEntity()
{
	CsmDbgMsg( "C_CascadeLight::LevelShutdownPostEntity\n" );
}

void CCascadeLightManager::Shutdown()
{
	CsmDbgMsg( "C_CascadeLight::Shutdown\n" );

	DeinitRenderTargets();
}

void CCascadeLightManager::DeinitRenderTargets()
{
	CsmDbgMsg( "C_CascadeLight::DeinitRenderTargets\n" );

	UnlockAllShadowDepthTextures();

	if ( m_bRenderTargetsAllocated )
	{
		m_DummyColorTexture.Shutdown();
		m_ShadowDepthTexture.Shutdown();
		m_ShadowDepthTextureStatic.Shutdown();

		if ( m_pMaterials[0] )
			m_pMaterials[0]->DecrementReferenceCount();
		m_pMaterials[0] = NULL;
		if ( m_pMaterials[1] )
			m_pMaterials[1]->DecrementReferenceCount();
		m_pMaterials[1] = NULL;
		if ( m_pMaterials[2] )
			m_pMaterials[2]->DecrementReferenceCount();
		m_pMaterials[2] = NULL;
		if ( m_pMaterials[3] )
			m_pMaterials[3]->DecrementReferenceCount();
		m_pMaterials[3] = NULL;
		if ( m_pMaterials[4] )
			m_pMaterials[4]->DecrementReferenceCount();
		m_pMaterials[4] = NULL;

		m_ShadowDepthTexture.Shutdown();
		m_DummyColorTexture.Shutdown();
		m_ShadowBufferTexture.Shutdown();
		
		m_bRenderTargetsAllocated = false;
		m_bUnknown992e = false;
		m_nFramesSinceLevelInit = 0;
		m_bStaticCacheDirty = false;
		m_nUnknown9938 = 0;
		m_bUnknown993c = false;
		m_bUnknown993d = false;
	}
}

bool CCascadeLightManager::IsEnabled() const
{
	if ( !C_CascadeLight::Get() || !C_CascadeLight::Get()->IsEnabled() || !cl_csm_enabled.GetBool() || !m_bRenderTargetsAllocated )
		return false;
	return true;
}

bool CCascadeLightManager::IsEnabledAndActive() const
{
	return IsEnabled() && ( C_CascadeLight::Get() != NULL );
}

void CCascadeLightManager::Draw3DDebugInfo()
{
	if ( !IsEnabled() )
		return;
			
	CFullCSMState &state = m_capturedState.m_CSMParallelSplit.IsValid() ? m_capturedState : m_curState;

	if ( !state.m_CSMParallelSplit.IsValid() )
		return;

	const bool zTest = cl_csm_debug_render_ztest.GetBool();

	const SunLightState_t &lightState = state.m_CSMParallelSplit.GetLightState();
	const CFrustum *pCascadeFrustums = lightState.m_CascadeFrustums; pCascadeFrustums;
	const ShadowFrustaDebugInfo_t *pDebugInfo = lightState.m_DebugInfo; pDebugInfo;
	//const SunLightShaderParamsCB_t &shadowParams = lightState.m_SunLightShaderParams;
	const VMatrix *pCascadeProjToTexMatrices = lightState.m_CascadeProjToTexMatrices; pCascadeProjToTexMatrices;
	const CFrustum &sceneFrustum = state.m_sceneFrustum;

	const VMatrix sceneWorldToView( sceneFrustum.GetView() );
	const VMatrix &sceneViewToProj = sceneFrustum.GetProj();
	const VMatrix sceneWorldToProj( sceneViewToProj * sceneWorldToView );
	VMatrix sceneProjToWorld;
	sceneWorldToProj.InverseGeneral( sceneProjToWorld );

	const Vector &vEye = sceneFrustum.GetCameraPosition(); 
	const Vector &vForward = sceneFrustum.CameraForward(); 
	const Vector &vLeft = sceneFrustum.CameraLeft(); 
	const Vector &vUp = sceneFrustum.CameraUp(); 

	const Vector vDirToLight( -state.m_shadowDir );

	COMPILE_TIME_ASSERT( 4 == MAX_SUN_LIGHT_SHADOW_CASCADE_SIZE );

	if ( cl_csm_debug_culling.GetBool() )
	{
		int s = 0, e = lightState.m_nShadowCascadeSize;
		if ( cl_csm_debug_culling_cascade.GetInt() >= 0 )
		{
			s = clamp( cl_csm_debug_culling_cascade.GetInt(), 0, (int)lightState.m_nShadowCascadeSize - 1 );
			e = s + 1;
		}
		for ( int i = s; i < e; ++i )
		{
			if ( lightState.m_CascadeVolumeCullers[i].HasBaseFrustum() )
			{
				VPlane basePlanes[CVolumeCuller::cNumBaseFrustumPlanes];
				lightState.m_CascadeVolumeCullers[i].GetBaseFrustumPlanes( basePlanes );
				int nPlaneCount = lightState.m_CascadeVolumeCullers[i].GetNumBaseFrustumPlanes();
				DebugRenderConvexPolyhedron( (Vector4D*)basePlanes, nPlaneCount, Vector( 1.0f, 1.0f, .2f ), true );
			}

			if ( lightState.m_CascadeVolumeCullers[i].HasInclusionVolume() )
				DebugRenderConvexPolyhedron( (Vector4D*)lightState.m_CascadeVolumeCullers[i].GetInclusionVolumePlanes(), lightState.m_CascadeVolumeCullers[i].GetNumInclusionVolumePlanes(), Vector( .3f, 1.0f, .3f ), true );

			if ( lightState.m_CascadeVolumeCullers[i].HasExclusionFrustum() )
				DebugRenderConvexPolyhedron( (Vector4D *)lightState.m_CascadeVolumeCullers[i].GetExclusionFrustumPlanes(), lightState.m_CascadeVolumeCullers[i].GetNumExclusionFrustumPlanes(), Vector( 1, .25f, .25f ), true );
		}

		return;
	}

	for ( uint nCascadeIndex = 0; nCascadeIndex < lightState.m_nShadowCascadeSize; ++nCascadeIndex )
	{
		const CFrustum &shadowFrustum = lightState.m_CascadeFrustums[ nCascadeIndex ];
		//const VMatrix &shadowWorldToView = shadowFrustum.GetView();
		//const VMatrix &shadowViewToProj = shadowFrustum.GetProj();

		VMatrix projToWorld( shadowFrustum.GetInvViewProj() );

		DebugRenderWireframeFrustum3D( projToWorld, g_vCascadeFrustumColors[nCascadeIndex], zTest );
	}

	Add3DLineOverlay( sceneFrustum.GetCameraPosition(), sceneFrustum.GetCameraPosition() + vDirToLight * 250.0f, Vector( 1, 1, 1 ), zTest );
		
	for ( uint nCascadeIndex = 0; nCascadeIndex <= lightState.m_nShadowCascadeSize; ++nCascadeIndex )
	{
		const VMatrix sceneWorldToView( sceneFrustum.GetView() );
		const VMatrix &sceneViewToProj = sceneFrustum.GetProj();

		VMatrix sceneProjToView;
		sceneViewToProj.InverseGeneral( sceneProjToView );

		VMatrix sceneViewToWorld;
		sceneWorldToView.InverseGeneral( sceneViewToWorld );

		Vector v[8];
		for ( uint z = 0; z < 2; ++z )
		{
			const float flZ = z ? 1.0f : 0.0f;

			for ( uint i = 0; i < 4; ++i )
			{
				Vector vViewspacePoint;
				sceneProjToView.V3Mul( Vector( CCSMFrustumDefinition::g_vProjFrustumVerts[i].x, CCSMFrustumDefinition::g_vProjFrustumVerts[i].y, flZ ), vViewspacePoint );

				// Scale the vector so its Z is -1.0f (negative viewspace Z is inside the frustum due to RH proj matrices)
								
				if ( ( z ) && ( nCascadeIndex < lightState.m_nShadowCascadeSize ) )
				{
					float flOneOverZ = 1.0f / vViewspacePoint.z;
					vViewspacePoint *= flOneOverZ;
					vViewspacePoint.z *= -1.0f;

					vViewspacePoint *= lightState.m_DebugInfo[nCascadeIndex].m_flSplitPlaneDistance;
				}
				else if ( ( !z ) && ( nCascadeIndex ) )
				{
					float flOneOverZ = 1.0f / vViewspacePoint.z;
					vViewspacePoint *= flOneOverZ;
					vViewspacePoint.z *= -1.0f;

					vViewspacePoint *= lightState.m_DebugInfo[nCascadeIndex - 1].m_flSplitPlaneDistance;
				}
				else
				{
					// flip xy to be consistent with the other cases
					vViewspacePoint.x *= -1.0f;
					vViewspacePoint.y *= -1.0f;
				}

				sceneViewToWorld.V3Mul( vViewspacePoint, v[i + z * 4] );
			}
		}

		if ( !nCascadeIndex )
		{
			Add3DLineOverlay( v[0], v[1], g_vCascadeFrustumColors[nCascadeIndex], zTest );
			Add3DLineOverlay( v[1], v[2], g_vCascadeFrustumColors[nCascadeIndex], zTest );
			Add3DLineOverlay( v[2], v[3], g_vCascadeFrustumColors[nCascadeIndex], zTest );
			Add3DLineOverlay( v[3], v[0], g_vCascadeFrustumColors[nCascadeIndex], zTest );
		}

		Add3DLineOverlay( v[4], v[5], g_vCascadeFrustumColors[nCascadeIndex], zTest );
		Add3DLineOverlay( v[5], v[6], g_vCascadeFrustumColors[nCascadeIndex], zTest );
		Add3DLineOverlay( v[6], v[7], g_vCascadeFrustumColors[nCascadeIndex], zTest );
		Add3DLineOverlay( v[7], v[4], g_vCascadeFrustumColors[nCascadeIndex], zTest );

		Add3DLineOverlay( v[0], v[4], g_vCascadeFrustumColors[nCascadeIndex], zTest );
		Add3DLineOverlay( v[1], v[5], g_vCascadeFrustumColors[nCascadeIndex], zTest );
		Add3DLineOverlay( v[2], v[6], g_vCascadeFrustumColors[nCascadeIndex], zTest );
		Add3DLineOverlay( v[3], v[7], g_vCascadeFrustumColors[nCascadeIndex], zTest );
	}

	Vector vFadeStart( vEye + vForward * lightState.m_flZLerpStartDist );
	Vector vFadeEnd( vEye + vForward * lightState.m_flZLerpEndDist );
	for ( uint y = 0; y < 8; y++ )
	{
		Add3DLineOverlay( 
			vFadeStart + vLeft * -300.0f + vUp * Lerp( y / 7.0f, -1.0f, 1.0f ) * 300.0f, 
			vFadeStart + vLeft *  300.0f + vUp * Lerp( y / 7.0f, -1.0f, 1.0f ) * 300.0f, 
			Vector( .1f, 0.0f, 1.0f ), true );
	}

	for ( uint y = 0; y < 8; y++ )
	{
		Add3DLineOverlay( 
			vFadeStart + vUp * -300.0f + vLeft * Lerp( y / 7.0f, -1.0f, 1.0f ) * 300.0f, 
			vFadeStart + vUp *  300.0f + vLeft * Lerp( y / 7.0f, -1.0f, 1.0f ) * 300.0f, 
			Vector( .1f, 0.0f, 1.0f ), true );
	}

	for ( uint y = 0; y < 8; y++ )
	{
		Add3DLineOverlay( 
			vFadeEnd + vLeft * -300.0f + vUp * Lerp( y / 7.0f, -1.0f, 1.0f ) * 300.0f, 
			vFadeEnd + vLeft *  300.0f + vUp * Lerp( y / 7.0f, -1.0f, 1.0f ) * 300.0f, 
			Vector( .1f, 0.5f, 1.0f ), true );
	}

	for ( uint y = 0; y < 8; y++ )
	{
		Add3DLineOverlay( 
			vFadeEnd + vUp * -300.0f + vLeft * Lerp( y / 7.0f, -1.0f, 1.0f ) * 300.0f, 
			vFadeEnd + vUp *  300.0f + vLeft * Lerp( y / 7.0f, -1.0f, 1.0f ) * 300.0f, 
			Vector( .1f, 0.5f, 1.0f ), true );
	}

	//DebugRenderWireframeFrustum3D( sceneFrustum.GetInvViewProj(), Vector( .4f, .4f, .8f ), zTest );
}

void CCascadeLightManager::Draw2DDebugInfo()
{
	if ( !IsEnabled() )
		return;

	CFullCSMState &state = m_capturedState.m_CSMParallelSplit.IsValid() ? m_capturedState : m_curState;

	if ( !state.m_CSMParallelSplit.IsValid() )
		return;

	const SunLightState_t &lightState = state.m_CSMParallelSplit.GetLightState();
	const CFrustum *pCascadeFrustums = lightState.m_CascadeFrustums;
	const ShadowFrustaDebugInfo_t *pDebugInfo = lightState.m_DebugInfo;
	//const SunLightShaderParamsCB_t &shadowParams = lightState.m_SunLightShaderParams;
	const VMatrix *pCascadeProjToTexMatrices = lightState.m_CascadeProjToTexMatrices;
	const CFrustum &sceneFrustum = state.m_sceneFrustum;

	const VMatrix sceneWorldToView( sceneFrustum.GetView() );
	const VMatrix &sceneViewToProj = sceneFrustum.GetProj();
	const VMatrix sceneWorldToProj( sceneViewToProj * sceneWorldToView );
	VMatrix sceneProjToWorld;
	sceneWorldToProj.InverseGeneral( sceneProjToWorld );
	
	m_debugPrimRenderer.Clear();

	int nFirstCascadeIndex = 0;
	int nLastCascadeIndex = (int)lightState.m_nShadowCascadeSize - 1;
	
#if defined( _GAMECONSOLE )	
	const int nShadowBufferDebugVisWidth  = 256;
	const int nShadowBufferDebugVisHeight = 256;
#else
	const int nShadowBufferDebugVisWidth  = 512;
	const int nShadowBufferDebugVisHeight = 512;
#endif

	for ( int nCascadeIndex = nFirstCascadeIndex; nCascadeIndex <= nLastCascadeIndex; ++nCascadeIndex )
	{
		const Rect_t &cascadeViewport = lightState.m_CascadeViewports[nCascadeIndex];

		int nPlacementX = nCascadeIndex & 1;
		int nPlacementY = nCascadeIndex >> 1;
		
		Rect_t destRect;

#if defined( _GAMECONSOLE )		
		destRect.x = 64 + ( nShadowBufferDebugVisWidth + 75 ) * nPlacementX;
		destRect.y = 64 + ( nShadowBufferDebugVisHeight + 75 ) * nPlacementY;
#else
		destRect.x = 16 + ( nShadowBufferDebugVisWidth + 75 ) * nPlacementX;
		destRect.y = 16 + ( nShadowBufferDebugVisHeight + 75 ) * nPlacementY;
#endif		
		destRect.width = nShadowBufferDebugVisWidth;
		destRect.height = nShadowBufferDebugVisHeight;

		VertexColor_t color( g_vCascadeFrustumColors[nCascadeIndex].x * 255, g_vCascadeFrustumColors[nCascadeIndex].y * 255, g_vCascadeFrustumColors[nCascadeIndex].z * 255, 255 );

		m_debugPrimRenderer.AddScreenspaceRect2D( destRect.x, destRect.y, destRect.x + destRect.width, destRect.y + destRect.height, color.r, color.g, color.b );

		m_debugPrimRenderer.RenderScreenspaceDepthTexture( 
			destRect.x, destRect.y, destRect.x + destRect.width, destRect.y + destRect.height, 
			(float)cascadeViewport.x / m_nDepthTextureResolution,
			(float)cascadeViewport.y / m_nDepthTextureResolution,
			(float)( cascadeViewport.x + cascadeViewport.width ) / m_nDepthTextureResolution,
			(float)( cascadeViewport.y + cascadeViewport.height ) / m_nDepthTextureResolution,
			m_ShadowDepthTexture, cl_csm_debug_vis_lo_range.GetFloat(), cl_csm_debug_vis_hi_range.GetFloat() );
							
		const CFrustum &shadowFrustum = pCascadeFrustums[ nCascadeIndex ];
		const VMatrix shadowWorldToView( shadowFrustum.GetView() );
		const VMatrix &shadowViewToProj = shadowFrustum.GetProj();

		const VMatrix shadowWorldToProj( shadowViewToProj * shadowWorldToView );

		const VMatrix shadowProjToTex( pCascadeProjToTexMatrices[nCascadeIndex] );

		const VMatrix sceneProjToTex( shadowProjToTex * ( shadowWorldToProj * sceneProjToWorld ) );

		VMatrix shadowTexToRect( 
			destRect.width,     0.0f,					0.0f,   destRect.x,
			0.0f,				destRect.height,		0.0f,   destRect.y,
			0.0f,				0.0f,					0.0f,	.5f,
			0.0f,				0.0f,					0.0f,	1.0f );

		const VMatrix sceneProjToRect( shadowTexToRect * sceneProjToTex );

		m_debugPrimRenderer.AddScreenspaceWireframeFrustum2D( sceneProjToRect, color, true );	

		if ( m_capturedState.m_CSMParallelSplit.IsValid() )
		{
			CFullCSMState &actualState = m_curState;
			const CFrustum &actualSceneFrustum = actualState.m_sceneFrustum;
			
			const VMatrix actualSceneWorldToView( actualSceneFrustum.GetView() );
			const VMatrix &actualSceneViewToProj = actualSceneFrustum.GetProj();

			const VMatrix actualSceneWorldToProj( actualSceneViewToProj * actualSceneWorldToView );
			VMatrix actualSceneProjToWorld;
			actualSceneWorldToProj.InverseGeneral( actualSceneProjToWorld );

			const VMatrix actualSceneProjToTex( shadowProjToTex * ( shadowWorldToProj * actualSceneProjToWorld ) );
			const VMatrix actualSceneProjToRect( shadowTexToRect * actualSceneProjToTex );

			VertexColor_t actualFrustumColor( 0, 255, 0, 255 );
			m_debugPrimRenderer.AddScreenspaceWireframeFrustum2D( actualSceneProjToRect, actualFrustumColor, true );	
		}
		
		VMatrix shadowWorldToRect( shadowTexToRect * ( shadowProjToTex * shadowWorldToProj ) );

		for ( uint i = 0; i < pDebugInfo[nCascadeIndex].m_nNumWorldFocusVerts; ++i )
		{
			const Vector &v = pDebugInfo[nCascadeIndex].m_WorldFocusVerts[i];
			Vector4D worldVert( v.x, v.y, v.z, 1.0f );

			Vector4D rectVert;
			shadowWorldToRect.V4Mul( worldVert, rectVert );

			rectVert *= ( 1.0f / rectVert.w );

			Vector2D points[4];
			points[0].Init( rectVert.x - 5, rectVert.y );
			points[1].Init( rectVert.x + 5, rectVert.y );
			points[2].Init( rectVert.x, rectVert.y - 5 );
			points[3].Init( rectVert.x, rectVert.y + 5);

			m_debugPrimRenderer.AddScreenspaceLineList2D( 2, points, VertexColor_t( 20, 255, 20, 255 ) );
		}

		for ( int nPrevSplitIndex = 0; nPrevSplitIndex < nCascadeIndex; ++nPrevSplitIndex )
		{
			const CFrustum &prevShadowFrustum = pCascadeFrustums[ nPrevSplitIndex ];
			const VMatrix prevShadowWorldToView( prevShadowFrustum.GetView() );
			const VMatrix &prevShadowViewToProj = prevShadowFrustum.GetProj();

			const VMatrix prevShadowWorldToProj( prevShadowViewToProj * prevShadowWorldToView );
			VMatrix prevShadowProjToWorld;
			prevShadowWorldToProj.InverseGeneral( prevShadowProjToWorld	);
			
			const VMatrix prevShadowProjToShadowRect( shadowTexToRect * ( shadowProjToTex * ( shadowWorldToProj * prevShadowProjToWorld ) ) );

			VertexColor_t prevSplitColor( g_vCascadeFrustumColors[nPrevSplitIndex].x * 255, g_vCascadeFrustumColors[nPrevSplitIndex].y * 255, g_vCascadeFrustumColors[nPrevSplitIndex].z * 255, 255 );

			m_debugPrimRenderer.AddScreenspaceWireframeFrustum2D( prevShadowProjToShadowRect, prevSplitColor, false );
		}
	}

	m_debugPrimRenderer.Render2D();
}

void CCascadeLightManager::DrawTextDebugInfo()
{
	CFullCSMState &curState = GetActiveState();

	uint cur_y = 105;

	ScreenText( 5, cur_y, 255, 95, 95, 255, "Active State: %s Pos:(%3.3f, %3.3f, %3.3f), Forward:(%3.3f, %3.3f, %3.3f), Left:(%3.3f, %3.3f, %3.3f), Up:(%3.3f, %3.3f, %3.3f)", 
		m_capturedState.m_CSMParallelSplit.IsValid() ? "CAP" : "CUR", 
		curState.m_sceneFrustum.GetCameraPosition().x, curState.m_sceneFrustum.GetCameraPosition().y, curState.m_sceneFrustum.GetCameraPosition().z,
		curState.m_sceneFrustum.CameraForward().x, curState.m_sceneFrustum.CameraForward().y, curState.m_sceneFrustum.CameraForward().z,
		curState.m_sceneFrustum.CameraLeft().x, curState.m_sceneFrustum.CameraLeft().y, curState.m_sceneFrustum.CameraLeft().z,
		curState.m_sceneFrustum.CameraUp().x, curState.m_sceneFrustum.CameraUp().y, curState.m_sceneFrustum.CameraUp().z );
	cur_y += 2;

	if ( GetClientWorldEntity() )
	{
		const Vector &worldMins = GetClientWorldEntity()->m_WorldMins;
		const Vector &worldMaxs = GetClientWorldEntity()->m_WorldMaxs;
	
		ScreenText( 5, cur_y, 255, 95, 95, 255, "World Bounds: (%f,%f,%f) - (%f,%f,%f)", 
			worldMins.x, worldMins.y, worldMins.z,
			worldMaxs.x, worldMaxs.y, worldMaxs.z );
		cur_y += 2;
	}
	
	uint m_nTotalAABB = 0;
	uint m_nTotalAABBPassed = 0;
	uint m_nTotalCenterHalfDiagonal = 0;
	uint m_nTotalCenterHalfDiagonalPassed = 0;

	uint i;
	for ( i = 0; i < 5; i++ )
	{
		CVolumeCuller &cascadeVolumeCuller = (i == 4) ? m_staticState.m_CSMParallelSplit.GetLightState().m_CascadeVolumeCullers[0] : (i == 3) ? m_curViewModelState.m_CSMParallelSplit.GetLightState().m_CascadeVolumeCullers[0] : curState.m_CSMParallelSplit.GetLightState().m_CascadeVolumeCullers[i];
		CVolumeCuller::CullCheckStats_t &cullStats = cascadeVolumeCuller.GetStats();
		
		ScreenText( 5, cur_y, 255, 95, 95, 255, "Cascade %u: Total AABB Cull Checks: %u, Passed: %u, Total World AABB Cull Checks: %u, Passed: %u", 
			i,
			cullStats.m_nTotalAABB, cullStats.m_nTotalAABBPassed,
			cullStats.m_nTotalCenterHalfDiagonal, cullStats.m_nTotalCenterHalfDiagonalPassed );
		cur_y += 2;

		m_nTotalAABB += cullStats.m_nTotalAABB;
		m_nTotalAABBPassed += cullStats.m_nTotalAABBPassed;
		m_nTotalCenterHalfDiagonal += cullStats.m_nTotalCenterHalfDiagonal;
		m_nTotalCenterHalfDiagonalPassed += cullStats.m_nTotalCenterHalfDiagonalPassed;
		
		cascadeVolumeCuller.ClearCullCheckStats();
	}

	ScreenText( 5, cur_y, 255, 95, 95, 255, "All Cascades: Total AABB Cull Checks: %u, Passed: %u, Total World AABB Cull Checks: %u, Passed: %u", 
		m_nTotalAABB, m_nTotalAABBPassed,
		m_nTotalCenterHalfDiagonal, m_nTotalCenterHalfDiagonalPassed );
	cur_y += 2;
}

void CCascadeLightManager::PreRender()
{
}

Vector CCascadeLightManager::GetShadowDirection()
{
	Vector vShadowDir( C_CascadeLight::Get()->GetShadowDirection() );
	if ( ( cl_csm_use_env_light_direction.GetBool() ) && ( C_CascadeLight::Get()->UseLightEnvAngles() ) && ( C_CascadeLight::Get()->GetEnvLightShadowDirection().Length() > .5f ) )
	{
		vShadowDir = C_CascadeLight::Get()->GetEnvLightShadowDirection();
	}

	if ( cl_csm_rot_override.GetBool() ) 
	{
		const float flRotDegPerSec = 20.0f;

		float flRotX = cl_csm_rot_x.GetFloat(), flRotY = cl_csm_rot_y.GetFloat();
		if ( m_flRotX[0] || m_flRotX[1] )
		{
			flRotX += m_flRotX[0] * gpGlobals->frametime * flRotDegPerSec;
			flRotX += m_flRotX[1] * gpGlobals->frametime * flRotDegPerSec;
			if ( flRotX > 360.0f )
				flRotX -= 360.0f;
			else if ( flRotX < 0.0f )
				flRotX += 360.0f;
			cl_csm_rot_x.SetValue( flRotX );
		}

		if ( m_flRotY[0] || m_flRotY[1] ) 
		{
			flRotY += m_flRotY[0] * gpGlobals->frametime * flRotDegPerSec;
			flRotY += m_flRotY[1] * gpGlobals->frametime * flRotDegPerSec;
			if ( flRotY > 360.0f )
				flRotY -= 360.0f;
			else if ( flRotY < 0.0f )
				flRotY += 360.0f;
			cl_csm_rot_y.SetValue( flRotY );
		}

		QAngle angles;
		angles.Init( flRotX, flRotY, cl_csm_rot_z.GetFloat() );
		AngleVectors( angles, &vShadowDir );
	}
	
	return vShadowDir.Normalized();
}

// bSetup only used on PS3 right now - to support 2 pass Build/Draw rendering 
// bSetup indicates whether to execute once per frame setup code, do this in the buildlist (1st pass) pass only
// Needed since this will get called twice on PS3 if 2 pass drawing is on
// bSetup = true otherwise
void CCascadeLightManager::ComputeShadowDepthTextures( const CViewSetup &viewSetup )
{
	m_bUnknown992e = false;

	static ConVarRef r_gbuffer_disable( "r_gbuffer_disable" );
	if ( r_gbuffer_disable.GetInt() )
		return;

	static ConVarRef nr_fps_spam( "nr_fps_spam" );
	static NRPerfStats_t s_Stats( "csmStats" );

	if ( m_nFramesSinceLevelInit < 10 )
	{
		m_nFramesSinceLevelInit++;
		return;
	}

	s_Stats.Start();

	m_bStateIsValid = false;
	m_bCSMIsActive = false;

	C_CascadeLight *pLight = C_CascadeLight::Get();
	if ( !pLight )
		return;

	float flLightRadius[3] = { pLight->m_fLightRadius1, pLight->m_fLightRadius2, pLight->m_fLightRadius3 };

	if ( cl_csm_volume_auto_mode_disabled.GetBool() && !pLight->m_bCSMVolumeManualMode && pLight->m_bXenMap && ( cl_csm_qualitymode.GetFloat() < 5.0f ) )
	{
		if ( m_bRenderTargetsAllocated )
		{
			materials->ReEnableRenderTargetAllocation_IRealizeIfICallThisAllTexturesWillBeUnloadedAndLoadTimeWillSufferHorribly();
			DeinitRenderTargets();
			materials->FinishRenderTargetAllocation();
		}
		return;
	}

	if ( !cl_csm_enabled.GetBool() || !g_pMaterialSystemHardwareConfig->SupportsCascadedShadowMapping() )
	{
		cl_csm_enabled.SetValue( 0 );

		if ( m_bRenderTargetsAllocated )
		{
			// This code path will only execute if CSM initializes successfully at startup, but is then disabled either from the console or a config/device change.
			materials->ReEnableRenderTargetAllocation_IRealizeIfICallThisAllTexturesWillBeUnloadedAndLoadTimeWillSufferHorribly();
			DeinitRenderTargets();
			materials->FinishRenderTargetAllocation();
		}
		
		return;
	}

	if ( !m_bRenderTargetsAllocated )
	{
		// If shadow depth texture is now needed but wasn't allocated, allocate it. 
		// (This is not a normal code path - it's only taken if the user turns on CSM from the console.)
		materials->ReEnableRenderTargetAllocation_IRealizeIfICallThisAllTexturesWillBeUnloadedAndLoadTimeWillSufferHorribly();
		InitRenderTargets();
		materials->FinishRenderTargetAllocation();
	}
	else if ( m_nCurRenderTargetQualityMode != GetCSMQualityMode() )
	{
		DeinitRenderTargets();
		
		// Quality level has changed - recreate render targets as they may change size.
		materials->ReEnableRenderTargetAllocation_IRealizeIfICallThisAllTexturesWillBeUnloadedAndLoadTimeWillSufferHorribly();
		InitRenderTargets();
		materials->FinishRenderTargetAllocation();
	}
	
	CMatRenderContextPtr pRenderContext( g_pMaterialSystem );

	if ( !m_bRenderTargetsAllocated || !pLight )
	{
		m_curState.Reset();
		m_curViewModelState.Reset();
		m_staticState.Reset();
	}
	else
	{
		Vector vShadowDir( GetShadowDirection() );

		color32 lightColor = pLight->GetColor();
		int lightColorScale = pLight->GetColorScale();
		
#ifdef _MSC_VER
		float flMaxShadowDist = cl_csm_max_shadow_dist.GetFloat();
		float flMaxStaticShadowDist = cl_csm_max_shadow_dist.GetFloat();
		if ( flMaxShadowDist <= 0.0f )
		{
			flMaxShadowDist = pLight->GetMaxShadowDist();
			flMaxStaticShadowDist = flMaxShadowDist;
			CSMQualityMode_t nQualityMode = GetCSMQualityMode();
			if ( nQualityMode >= CSMQUALITY_HIGH )
			{
				if ( pLight->m_bXenMap )
				{
					if ( nQualityMode > CSMQUALITY_HIGH )
					{
						if ( flMaxShadowDist > 1500.0f )
							flMaxShadowDist = 1500.0f;
					}
					else
					{
						if ( flMaxShadowDist > 1200.0f )
							flMaxShadowDist = 1200.0f;
					}
				}
				flMaxStaticShadowDist = flMaxShadowDist;
			}
			else if ( nQualityMode == CSMQUALITY_VERY_LOW )
			{
				flMaxShadowDist = MIN( 300.0f, flMaxShadowDist );
				flMaxStaticShadowDist = flMaxShadowDist;
				if ( flMaxStaticShadowDist < 400.0f )
					flMaxStaticShadowDist = 400.0f;
				else if ( flMaxStaticShadowDist > 500.0f )
					flMaxStaticShadowDist = 500.0f;
			}
			else if ( nQualityMode == CSMQUALITY_LOW )
			{
				flMaxShadowDist = MIN( 300.0f, flMaxShadowDist );
				flMaxStaticShadowDist = flMaxShadowDist;
				if ( flMaxStaticShadowDist < 400.0f )
					flMaxStaticShadowDist = 400.0f;
				else if ( flMaxStaticShadowDist > 500.0f )
					flMaxStaticShadowDist = 500.0f;
			}
			else if ( nQualityMode == CSMQUALITY_MEDIUM )
			{
				flMaxShadowDist = MIN( 600.0f, flMaxShadowDist );
				flMaxStaticShadowDist = flMaxShadowDist;
				if ( flMaxStaticShadowDist < 400.0f )
					flMaxStaticShadowDist = 400.0f;
				else if ( flMaxStaticShadowDist > 600.0f )
					flMaxStaticShadowDist = 600.0f;
			}

			if ( flMaxShadowDist <= 0.0f )
			{
				flMaxShadowDist = 400.0f;
				flMaxStaticShadowDist = 400.0f;
			}
		}
#else
		float flMaxStaticShadowDist = cl_csm_max_shadow_dist.GetFloat();
		float flMaxShadowDist = cl_csm_max_shadow_dist.GetFloat();
		if ( flMaxShadowDist <= 0.0f )
		{
			flMaxStaticShadowDist = pLight->GetMaxShadowDist();
			flMaxShadowDist = flMaxStaticShadowDist;
			CSMQualityMode_t nQualityMode = GetCSMQualityMode();
			if ( nQualityMode > CSMQUALITY_MEDIUM )
			{
				if ( pLight->m_bXenMap )
				{
					if ( nQualityMode != CSMQUALITY_HIGH )
						flMaxStaticShadowDist = MIN( 1500.0f, flMaxStaticShadowDist );
					else
						flMaxStaticShadowDist = MIN( 1200.0f, flMaxStaticShadowDist );
					flMaxShadowDist = flMaxStaticShadowDist;
				}
			}
			else if ( nQualityMode == CSMQUALITY_VERY_LOW )
			{
				flMaxShadowDist = Min( flMaxStaticShadowDist, 300.0f );
				flMaxStaticShadowDist = Min( Max( flMaxShadowDist, 400.0f ), 500.0f );
			}
			else if ( nQualityMode == CSMQUALITY_LOW )
			{
				flMaxShadowDist = Min( flMaxStaticShadowDist, 300.0f );
				flMaxStaticShadowDist = Min( Max( flMaxShadowDist, 400.0f ), 500.0f );
			}
			else if ( nQualityMode == CSMQUALITY_MEDIUM )
			{
				flMaxShadowDist = Min( flMaxStaticShadowDist, 600.0f );
				flMaxStaticShadowDist = Min( Max( flMaxShadowDist, 400.0f ), 600.0f );
			}

			if ( flMaxShadowDist <= 0.0f )
				flMaxShadowDist = flMaxStaticShadowDist = 400.0f;
		}
#endif

		SunLightState_t &staticLightState = m_staticState.m_CSMParallelSplit.GetLightState();
		static float s_flNextStaticVolumeUpdate = -1.0f;
		bool bUpdateStatic = false;
		if ( !pLight->m_bCSMVolumeManualMode )
		{
			if ( gpGlobals->curtime > s_flNextStaticVolumeUpdate )
			{
				Vector vecOrigin = C_BasePlayer::GetLocalPlayer()->GetAbsOrigin();
				staticLightState.m_vecStaticBoundsMin = Vector( vecOrigin.x - flMaxStaticShadowDist, vecOrigin.y - flMaxStaticShadowDist, pLight->m_vecSceneBounds_Min.z );
				staticLightState.m_vecStaticBoundsMax = Vector( vecOrigin.x + flMaxStaticShadowDist, vecOrigin.y + flMaxStaticShadowDist, pLight->m_vecSceneBounds_Max.z );
				staticLightState.m_bStaticBoundsValid = true;
				s_flNextStaticVolumeUpdate = gpGlobals->curtime + cl_csm_volume_update_rate.GetFloat();
				bUpdateStatic = true;
			}
		}
		else
		{
			staticLightState.m_vecStaticBoundsMin = pLight->m_vecBounds_Min;
			staticLightState.m_vecStaticBoundsMax = pLight->m_vecBounds_Max;
			staticLightState.m_bStaticBoundsValid = pLight->m_bBoundsReady;
		}



		if ( m_bUnknown993c || cl_csm_cascade_static_force_on.GetBool() )
		{
			if ( !staticLightState.m_bStaticBoundsValid )
				return;

			if ( cl_csm_cascade_static_cache_disable.GetBool() || pLight->m_bStaticCacheDirty )
			{
				pLight->m_bStaticCacheDirty = false;
				bUpdateStatic = true;
			}
		}
		else
		{
			pLight->m_bStaticCacheDirty = false;
			bUpdateStatic = false;
		}

		CViewSetup viewModelViewSetup( viewSetup );
		if ( !bUpdateStatic )
		{
			flMaxShadowDist = clamp<float>( flMaxShadowDist, 1.0f, 10000.0f );
			m_curState.Update( viewSetup, vShadowDir, lightColor, lightColorScale, flMaxShadowDist, cl_csm_max_visible_dist.GetFloat(), ( m_nUnknown9938 > 1 ) ? MAX_CSM_CASCADES : 1, 0, GetCSMQualityMode(), m_nUnknown9938 == 1 );

			if ( m_bUnknown993d )
			{
				viewModelViewSetup.zNear = .5f;
				viewModelViewSetup.zFar = cl_csm_viewmodel_farz.GetFloat();
				m_curViewModelState.Update( viewModelViewSetup, vShadowDir, lightColor, lightColorScale, cl_csm_viewmodel_max_shadow_dist.GetFloat(), cl_csm_viewmodel_max_visible_dist.GetFloat(), 1, 3, GetCSMQualityMode(), true );
			}
		}
		else
		{
			m_staticState.Update( viewSetup, vShadowDir, lightColor, lightColorScale, flMaxStaticShadowDist, cl_csm_max_visible_dist.GetFloat(), 1, 0, GetCSMQualityMode(), true );
		}

		if ( cl_csm_convar_override.GetBool() )
		{
			int nColor[3];
			UTIL_StringToIntArray( nColor, 3, cl_csm_shadow_color.GetString() );
			Vector4D vColor( nColor[0] / 255.0f, nColor[1] / 255.0f, nColor[2] / 255.0f, cl_csm_shadow_color_intensity.GetFloat() );
			if ( cl_csm_shadow_color_GAMMA.GetBool() )
			{
				vColor.x = GammaToLinearFullRange( vColor.x ) * vColor.w * 3.0f;
				vColor.y = GammaToLinearFullRange( vColor.y ) * vColor.w * 3.0f;
				vColor.z = GammaToLinearFullRange( vColor.z ) * vColor.w * 3.0f;
				vColor.w = 1.0f / g_pMaterialSystemHardwareConfig->GetLightMapScaleFactor();
			}

			CascadedShadowMappingState_t &curParams = m_curState.m_CSMParallelSplit.GetLightState().m_SunLightShaderParams;
			curParams.m_vLightColor = vColor;
			CascadedShadowMappingState_t &staticParams = staticLightState.m_SunLightShaderParams;
			staticParams.m_vLightColor = vColor;
		}

		if ( !cl_csm_softshadow_override.GetBool() )
		{
			CascadedShadowMappingState_t &curParams = m_curState.m_CSMParallelSplit.GetLightState().m_SunLightShaderParams;
			for ( int i = 0; i < 3; i++ )
			{
				curParams.m_vecCascadeNearFarRadius[i].z = flLightRadius[i];
				curParams.m_vecCascadeNearFarRadius[i].w = flLightRadius[i];
			}
			CascadedShadowMappingState_t &staticParams = staticLightState.m_SunLightShaderParams;
			staticParams.m_vecCascadeNearFarRadius[0].z = flLightRadius[2];
			staticParams.m_vecCascadeNearFarRadius[0].w = flLightRadius[2];
		}

		if ( cl_csm_capture_state.GetInt() )
		{
			if ( cl_csm_capture_state.GetInt() == 1 )
				m_capturedState = m_curState;
			else
				m_capturedState = m_staticState;
			cl_csm_capture_state.SetValue( 0 );
		}

		if ( cl_csm_clear_captured_state.GetInt() )
		{
			cl_csm_clear_captured_state.SetValue( 0 );
			m_capturedState.Clear();
		}

		if ( bUpdateStatic )
		{
			m_bUnknown992e = true;
			RenderViews( m_staticState, false );
		}

		if ( m_nUnknown9938 > 0 )
		{
			if ( m_bStaticCacheDirty || cl_csm_cascade_dynamic_clear_everyframe.GetBool() )
			{
				pRenderContext->ClearColor4ub( 255, 255, 255, 255 );
				pRenderContext->PushRenderTargetAndViewport( m_DummyColorTexture, m_ShadowDepthTexture, 0, 0, m_nDepthTextureResolution, m_nDepthTextureResolution );
				pRenderContext->ClearBuffers( true, true, true );
				pRenderContext->CullMode( MATERIAL_CULLMODE_NONE );
				pRenderContext->Bind( m_pMaterials[4] );
				g_NewRenderer.m_pLightMesh2->Draw();
				pRenderContext->PopRenderTargetAndViewport();
			}

			RenderViews( m_curState, false );

			if ( m_bUnknown993d && cl_csm_viewmodel_shadows.GetBool() )
			{
				RenderViews( m_curViewModelState, true );
			}
		}

		m_bCSMIsActive = true;
		m_bStateIsValid = true;
	}

	if ( m_bCSMIsActive )
	{
		if ( cl_csm_debug_2d.GetBool() )
		{
			// Draw the text here so it doesn't lag 1 frame behind the other debug info
			DrawTextDebugInfo();
		}
	}

	m_bStateIsValid = m_bCSMIsActive;
	m_bStaticCacheDirty = false;

	s_Stats.End();
	if ( nr_fps_spam.GetInt() > 0 )
#ifdef _MSC_VER
		s_Stats.Print();
#else
		DevMsg( " %s - ms : %g  Avg: %g \n", s_Stats.m_szName, s_Stats.m_flLast, s_Stats.m_flAvg );
#endif
}

void CCascadeLightManager::UnlockAllShadowDepthTextures()
{
	if ( m_bCSMIsActive )
	{
		CMatRenderContextPtr pRenderContext( g_pMaterialSystem );
		pRenderContext->SetCascadedShadowMapping( false );
		pRenderContext->SetCascadedShadowMappingState( GetActiveState().m_CSMParallelSplit.GetLightState().m_SunLightShaderParams, NULL );

		m_bCSMIsActive = false;
	}
}

void CCascadeLightManager::DisableCSM( bool bUnused )
{
	CMatRenderContextPtr pRenderContext( g_pMaterialSystem );
	m_bCSMIsActive = false;
	pRenderContext->SetCascadedShadowMapping( false );
	pRenderContext->SetCascadedShadowMappingState( GetActiveState().m_CSMParallelSplit.GetLightState().m_SunLightShaderParams, NULL );
}

void CCascadeLightManager::RequestCSMActive()
{
	m_bCSMIsActive = true;
}

void CCascadeLightManager::CFullCSMState::Update( const CViewSetup &viewSetup, const Vector &shadowDir, color32 lightColor, int lightColorScale, float flMaxShadowDist, float flMaxVisibleDist, uint nMaxCascadeSize, uint nAtlasFirstCascadeIndex, int nCSMQualityLevel, bool bSetAllCascadesToFirst, int nOnlyCascade )
{
	m_shadowDir = shadowDir;
	m_flMaxShadowDist = flMaxShadowDist;
	m_flMaxVisibleDist = flMaxVisibleDist;
	m_nMaxCascadeSize = nMaxCascadeSize;
	
	m_flSceneAspectRatio = viewSetup.ComputeViewMatrices( &m_sceneWorldToView, &m_sceneViewToProj, &m_sceneWorldToProj );

	m_sceneFrustum.BuildFrustumFromParameters( viewSetup.origin, viewSetup.angles, viewSetup.zNear, viewSetup.zFar, viewSetup.fov, m_flSceneAspectRatio, m_sceneWorldToView, m_sceneViewToProj );

	SunLightViewState_t sunLightViewState;
	sunLightViewState.m_Direction = shadowDir;
	sunLightViewState.m_LightColor = lightColor;
	sunLightViewState.m_LightColorScale = lightColorScale;
	sunLightViewState.m_flMaxShadowDist = flMaxShadowDist;
	sunLightViewState.m_flMaxVisibleDist = flMaxVisibleDist;
	sunLightViewState.m_frustum = m_sceneFrustum;
	sunLightViewState.m_nMaxCascadeSize = nMaxCascadeSize;
	sunLightViewState.m_nAtlasFirstCascadeIndex = nAtlasFirstCascadeIndex;
	sunLightViewState.m_nCSMQualityLevel = nCSMQualityLevel;
	sunLightViewState.m_bSetAllCascadesToFirst = bSetAllCascadesToFirst;
	m_CSMParallelSplit.Update( sunLightViewState, nOnlyCascade );
	
	m_bValid = ( m_CSMParallelSplit.GetLightState().m_nShadowCascadeSize != 0 );
}

#ifndef _MSC_VER
bool CCascadeLightManager::GetUnknown992e() const
{
	return m_bUnknown992e;
}
#endif

void CCascadeLightManager::RenderShadowBuffer( const CViewSetup &viewSetup, bool bViewModel )
{
	static ConVarRef nr_fps_spam( "nr_fps_spam" );
	static NRPerfStats_t s_Stats( "csmStatsPP" );
	s_Stats.Start();

	CMatRenderContextPtr pRenderContext( g_pMaterialSystem );

	if ( !IsEnabledAndActive() || !m_bStateIsValid )
		return;

	m_bCSMIsActive = true;

	if ( !bViewModel )
		pRenderContext->SetGBufferTexDepth( g_NewRenderer.m_GBufDepthRT );
	else
		pRenderContext->SetGBufferTexDepth( g_NewRenderer.m_GBufDepthRT2 );

	int nWidth = m_ShadowBufferTexture->GetActualWidth();
	int nHeight = m_ShadowBufferTexture->GetActualHeight();
	int nTextureWidth = m_ShadowBufferTexture->GetActualWidth();
	int nTextureHeight = m_ShadowBufferTexture->GetActualHeight();
	float flScaleX = (float)nWidth / (float)nTextureWidth;
	float flScaleY = (float)nHeight / (float)nTextureHeight;

	pRenderContext->PushRenderTargetAndViewport( m_ShadowBufferTexture );
	pRenderContext->ClearColor4ub( 255, 255, 255, 255 );
	pRenderContext->ClearBuffers( true, true, true );
	pRenderContext->CullMode( MATERIAL_CULLMODE_NONE );

	if ( ( m_bUnknown993c || cl_csm_cascade_static_force_on.GetBool() ) && !cl_csm_cascade_static_ignore.GetBool() )
	{
		CascadedShadowMappingState_t &params = m_staticState.m_CSMParallelSplit.GetLightState().m_SunLightShaderParams;
		params.m_bIsRenderingViewModels = false;
		params.m_matData1 = g_NewRenderer.m_GBufferState.m_matProjectionToWorld;
		params.m_flData0 = flScaleX;
		params.m_flData1 = flScaleY;
		pRenderContext->SetCascadedShadowMappingState( params, m_ShadowDepthTextureStatic );
		pRenderContext->DrawScreenSpaceRectangle( m_pMaterials[3], 0, 0, nWidth, nHeight, 0, 0, nWidth - 2, nHeight - 2, nWidth, nHeight );
	}

	if ( ( m_nUnknown9938 > 0 ) && !cl_csm_cascade_dynamic_ignore.GetBool() )
	{
		CascadedShadowMappingState_t &params = m_curState.m_CSMParallelSplit.GetLightState().m_SunLightShaderParams;
		params.m_bIsRenderingViewModels = false;
		params.m_matData1 = g_NewRenderer.m_GBufferState.m_matProjectionToWorld;
		params.m_flData0 = flScaleX;
		params.m_flData1 = flScaleY;
		pRenderContext->SetCascadedShadowMappingState( params, m_ShadowDepthTexture );
		pRenderContext->DrawScreenSpaceRectangle( m_pMaterials[0], 0, 0, nWidth, nHeight, 0, 0, nWidth - 2, nHeight - 2, nWidth, nHeight );
	}

	pRenderContext->PopRenderTargetAndViewport();

	if ( !bViewModel && !cl_csm_cascade_viewmodel_ignore.GetBool() )
	{
		if ( m_nCurRenderTargetQualityMode < CSMQUALITY_HIGH )
		{
			CascadedShadowMappingState_t &params = m_staticState.m_CSMParallelSplit.GetLightState().m_SunLightShaderParams;
			params.m_bIsRenderingViewModels = false;
			params.m_matData1 = g_NewRenderer.m_GBufferState.m_matData1;
			params.m_flData0 = flScaleX;
			params.m_flData1 = flScaleY;
			pRenderContext->SetCascadedShadowMappingState( params, m_ShadowDepthTextureStatic );
		}
		else if ( m_nCurRenderTargetQualityMode == CSMQUALITY_HIGH )
		{
			CascadedShadowMappingState_t &params = m_curState.m_CSMParallelSplit.GetLightState().m_SunLightShaderParams;
			params.m_bIsRenderingViewModels = false;
			params.m_matData1 = g_NewRenderer.m_GBufferState.m_matData1;
			params.m_flData0 = flScaleX;
			params.m_flData1 = flScaleY;
			pRenderContext->SetCascadedShadowMappingState( params, m_ShadowDepthTexture );
		}
		else
		{
			CascadedShadowMappingState_t &params = m_curViewModelState.m_CSMParallelSplit.GetLightState().m_SunLightShaderParams;
			params.m_bIsRenderingViewModels = false;
			params.m_matData1 = g_NewRenderer.m_GBufferState.m_matData1;
			params.m_flData0 = flScaleX;
			params.m_flData1 = flScaleY;
			pRenderContext->SetCascadedShadowMappingState( params, m_ShadowDepthTexture );
		}

		pRenderContext->PushRenderTargetAndViewport( m_ShadowBufferTexture, g_NewRenderer.m_GBufDepth, 0, 0, nWidth, nHeight );
		pRenderContext->SetStencilEnable( true );
		pRenderContext->SetStencilReferenceValue( 0xff );
		pRenderContext->SetStencilCompareFunction( STENCILCOMPARISONFUNCTION_EQUAL );
		pRenderContext->SetStencilPassOperation( STENCILOPERATION_KEEP );
		pRenderContext->SetStencilZFailOperation( STENCILOPERATION_KEEP );
		pRenderContext->SetStencilFailOperation( STENCILOPERATION_KEEP );
		pRenderContext->SetStencilTestMask( 0xf0 );
		pRenderContext->SetStencilWriteMask( 0 );
		pRenderContext->DrawScreenSpaceRectangle( m_pMaterials[1], 0, 0, nWidth, nHeight, 0, 0, nWidth - 2, nHeight - 2, nWidth, nHeight );
		pRenderContext->SetStencilEnable( false );
		pRenderContext->PopRenderTargetAndViewport();
	}

	pRenderContext->CullMode( MATERIAL_CULLMODE_CCW );
	pRenderContext->SetCascadedShadowMapping( m_bCSMIsActive );
	if ( m_bCSMIsActive )
	{
		if ( m_nUnknown9938 > 0 )
			pRenderContext->SetCascadedShadowMappingState( GetActiveState().m_CSMParallelSplit.GetLightState().m_SunLightShaderParams, m_ShadowBufferTexture );
		else
			pRenderContext->SetCascadedShadowMappingState( m_staticState.m_CSMParallelSplit.GetLightState().m_SunLightShaderParams, m_ShadowBufferTexture );
	}

	m_bStateIsValid = m_bCSMIsActive;
	pRenderContext->Flush();

	s_Stats.End();
	if ( nr_fps_spam.GetInt() > 0 )
		DevMsg( " %s - ms : %g  Avg: %g \n", s_Stats.m_szName, s_Stats.m_flLast, s_Stats.m_flAvg );
}

void CCascadeLightManager::BeginViewModelRendering()
{
	if ( !IsEnabledAndActive() || !m_bStateIsValid )
		return;

	if ( !cl_csm_viewmodel_shadows.GetBool() )
		DisableCSM( false );

	m_curViewModelState.m_CSMParallelSplit.GetLightState().m_SunLightShaderParams.m_bIsRenderingViewModels = true;
}

void CCascadeLightManager::EndViewModelRendering()
{
	if ( !IsEnabledAndActive() || !m_bStateIsValid )
		return;

	if ( !cl_csm_viewmodel_shadows.GetBool() )
		m_bCSMIsActive = true;

	m_curViewModelState.m_CSMParallelSplit.GetLightState().m_SunLightShaderParams.m_bIsRenderingViewModels = false;
}

void CCascadeLightManager::RenderViews( CCascadeLightManager::CFullCSMState &state, bool bIncludeViewModels, int nOnlyCascade )
{
	SunLightState_t &lightState = state.m_CSMParallelSplit.GetLightState();

	bool bConVarOverride = cl_csm_convar_override.GetBool();
#ifdef _MSC_VER
	C_CascadeLight *pCascadeLight = C_CascadeLight::Get();
#endif

	float flSlopeScaleDepthBiases[4] = { cl_csm_slopescaledepthbias_c0.GetFloat(), cl_csm_slopescaledepthbias_c1.GetFloat(), cl_csm_slopescaledepthbias_c2.GetFloat(), cl_csm_slopescaledepthbias_c3.GetFloat() };
	float flDepthBiases[4] = { cl_csm_depthbias_c0.GetFloat(), cl_csm_depthbias_c1.GetFloat(), cl_csm_depthbias_c2.GetFloat(), cl_csm_depthbias_c3.GetFloat() };

#ifdef _MSC_VER
	int nCascadeIndex = 0;
#endif
	CMatRenderContextPtr pRenderContext( materials );

#ifdef _MSC_VER
	if ( (int)lightState.m_nShadowCascadeSize > 0 )
	{
		const CascadeRenderFlags_t *pRenderFlags = lightState.m_CascadeRenderFlags;
		do
		{
			if ( !( ( m_nUnknown9938 > 0 ) && ( nCascadeIndex >= m_nUnknown9938 ) ) &&
				 !( ( nOnlyCascade >= 0 ) && ( nOnlyCascade != nCascadeIndex ) ) )
			{
#else
	for ( int nCascadeIndex = 0; nCascadeIndex < (int)lightState.m_nShadowCascadeSize; ++nCascadeIndex )
	{
		if ( ( m_nUnknown9938 > 0 ) && ( nCascadeIndex >= m_nUnknown9938 ) )
			continue;
		if ( ( nOnlyCascade != nCascadeIndex ) && ( nOnlyCascade >= 0 ) )
			continue;
#endif

		CViewSetup shadowView;
		shadowView.m_flAspectRatio = 1.0f;
		shadowView.x = lightState.m_CascadeViewports[nCascadeIndex].x;
		shadowView.y = lightState.m_CascadeViewports[nCascadeIndex].y;
		shadowView.width = lightState.m_CascadeViewports[nCascadeIndex].width;
		shadowView.height = lightState.m_CascadeViewports[nCascadeIndex].height;
		shadowView.m_bRenderToSubrectOfLargerScreen = true;

		const CFrustum &cascadeFrustum = lightState.m_CascadeFrustums[nCascadeIndex];

		// Force custom matrices, to avoid FP precision issues causing shadow continuity problems. (We need precise control over the matrices used for rendering.)
		if ( cl_csm_use_forced_view_matrices.GetBool() )
		{
			shadowView.m_bCustomViewMatrix = true;
			// Argh - m_matCustomViewMatrix is actually a custom world->camera matrix, not world->view!
			// The view->camera matrix only has 0,-1,1 values so it shouldn't affect precision.
			shadowView.m_matCustomViewMatrix = ( g_matViewToCameraMatrix * VMatrix( cascadeFrustum.GetView() ) ).As3x4();

			shadowView.m_bCustomProjMatrix = true;
			shadowView.m_matCustomProjMatrix = cascadeFrustum.GetProj();
		}

		cascadeFrustum.GetClipSpaceBounds( shadowView.m_OrthoLeft, shadowView.m_OrthoBottom, shadowView.m_OrthoRight, shadowView.m_OrthoTop );
		shadowView.origin = cascadeFrustum.GetCameraPosition();
		shadowView.angles = cascadeFrustum.GetCameraAngles();
		shadowView.zNear = shadowView.zNearViewmodel = cascadeFrustum.GetCameraNearPlane();
		shadowView.zFar = shadowView.zFarViewmodel = cascadeFrustum.GetCameraFarPlane();

		if ( cl_csm_debug_2d.GetBool() && cl_csm_use_forced_view_matrices.GetBool() && cl_csm_hack_proj_matrices_for_cull_debugging.GetBool() ) 
		{
			MatrixBuildOrtho( 
				shadowView.m_matCustomProjMatrix, 
				Lerp( -2.0f, shadowView.m_OrthoLeft, shadowView.m_OrthoRight ),
				Lerp( -2.0f, shadowView.m_OrthoTop, shadowView.m_OrthoBottom ),
				Lerp( -2.0f, shadowView.m_OrthoRight, shadowView.m_OrthoLeft ),
				Lerp( -2.0f, shadowView.m_OrthoBottom, shadowView.m_OrthoTop ),
				shadowView.zNear, 
				shadowView.zFar );
		}

		shadowView.m_bDoBloomAndToneMapping = false;

		// Set depth bias factors specific to this cascade
		float flShadowSlopeScaleDepthBias = flSlopeScaleDepthBiases[nCascadeIndex];
		float flShadowDepthBias = flDepthBiases[nCascadeIndex];

		if ( bConVarOverride )
		{
			static ConVar *s_csm_slopescales[4] = { &cl_csm_slopescaledepthbias_c0, &cl_csm_slopescaledepthbias_c1, &cl_csm_slopescaledepthbias_c2, &cl_csm_slopescaledepthbias_c3 };
			static ConVar *s_csm_depthbias[4] = { &cl_csm_depthbias_c0, &cl_csm_depthbias_c1, &cl_csm_depthbias_c2, &cl_csm_depthbias_c3 };

			flShadowSlopeScaleDepthBias = s_csm_slopescales[nCascadeIndex]->GetFloat();
			flShadowDepthBias = s_csm_depthbias[nCascadeIndex]->GetFloat();
		}

		if ( bIncludeViewModels )
		{
#ifdef _MSC_VER
			if ( bConVarOverride )
			{
				flShadowSlopeScaleDepthBias = cl_csm_viewmodel_slopescaledepthbias.GetFloat();
				flShadowDepthBias = cl_csm_viewmodel_depthbias.GetFloat();
			}
			else
			{
				flShadowSlopeScaleDepthBias = pCascadeLight->m_fViewModelSlopescaledepthbias;
				flShadowDepthBias = pCascadeLight->m_fViewModelDepthbias;
			}
#else
			flShadowSlopeScaleDepthBias = cl_csm_viewmodel_slopescaledepthbias.GetFloat();
			flShadowDepthBias = cl_csm_viewmodel_depthbias.GetFloat();
#endif
		}

		if ( lightState.m_bStaticCascade )
		{
			flShadowSlopeScaleDepthBias = cl_csm_slopescaledepthbias_static.GetFloat();
			flShadowDepthBias = cl_csm_depthbias_static.GetFloat();
		}

		pRenderContext->SetShadowDepthBiasFactors( flShadowSlopeScaleDepthBias, flShadowDepthBias );
		pRenderContext->CullMode( MATERIAL_CULLMODE_NONE );

		shadowView.m_bOrtho = true;
		shadowView.m_bCSMView = true;
		
		CVolumeCuller &volumeCuller = lightState.m_CascadeVolumeCullers[nCascadeIndex];
		if ( !lightState.m_bStaticCascade && ( GetCSMQualityMode() <= CSMQUALITY_LOW ) )
		{
			volumeCuller.SetCullSmallObjects( true, cl_csm_cull_small_prop_threshold_volume.GetFloat() );
		}
		else
		{
			volumeCuller.SetCullSmallObjects( false, 1e+10f );
		}

		shadowView.m_pCSMVolumeCuller = &volumeCuller;

		// Render to the shadow depth texture with appropriate view
#ifdef _MSC_VER
		if ( lightState.m_bStaticCascade )
		{
			const bool *pFlags = lightState.m_CascadeRenderFlags[0];
			view->UpdateCSMShadowDepthTexture( m_DummyColorTexture, m_ShadowDepthTextureStatic, shadowView, pFlags[0], pFlags[1], pFlags[2], pFlags[3], pFlags[4], false );
		}
		else
		{
			const bool *pFlags = bIncludeViewModels ? lightState.m_CascadeRenderFlags[0] : *pRenderFlags;
			view->UpdateCSMShadowDepthTexture( m_DummyColorTexture, m_ShadowDepthTexture, shadowView, pFlags[0], pFlags[1], pFlags[2], pFlags[3], pFlags[4], true );
		}
			}
			++nCascadeIndex;
			++pRenderFlags;
		} while ( nCascadeIndex < (int)lightState.m_nShadowCascadeSize );
#else
		if ( !lightState.m_bStaticCascade )
		{
			const bool *pFlags = bIncludeViewModels ? lightState.m_CascadeRenderFlags[0] : lightState.m_CascadeRenderFlags[nCascadeIndex];
			view->UpdateCSMShadowDepthTexture( m_DummyColorTexture, m_ShadowDepthTexture, shadowView, pFlags[0], pFlags[1], pFlags[2], pFlags[3], pFlags[4], true );
		}
		else
		{
			const bool *pFlags = lightState.m_CascadeRenderFlags[0];
			view->UpdateCSMShadowDepthTexture( m_DummyColorTexture, m_ShadowDepthTextureStatic, shadowView, pFlags[0], pFlags[1], pFlags[2], pFlags[3], pFlags[4], false );
		}
#endif
	}

	pRenderContext->CullMode( MATERIAL_CULLMODE_CCW );
	pRenderContext->Flush();
}

void CCascadeLightManager::BeginReflectionView()
{
	if ( !IsEnabledAndActive() || !m_bStateIsValid )
		return;
	if ( ( GetCSMQualityMode() >= CSMQUALITY_MEDIUM ) && !cl_csm_force_no_csm_in_reflections.GetBool() )
		return;

	DisableCSM( false );
}

void CCascadeLightManager::EndReflectionView()
{
	if ( !IsEnabledAndActive() || !m_bStateIsValid )
		return;
	if ( ( GetCSMQualityMode() >= CSMQUALITY_MEDIUM ) && !cl_csm_force_no_csm_in_reflections.GetBool() )
		return;

	m_bCSMIsActive = true;
}

void CCascadeLightManager::BeginRefractionView()
{
	if ( !IsEnabledAndActive() || !m_bStateIsValid )
		return;
	if ( ( GetCSMQualityMode() >= CSMQUALITY_MEDIUM ) && !cl_csm_force_no_csm_in_refractions.GetBool() )
		return;

	DisableCSM( false );
}

void CCascadeLightManager::EndRefractionView()
{
	if ( !IsEnabledAndActive() || !m_bStateIsValid )
		return;
	if ( ( GetCSMQualityMode() >= CSMQUALITY_MEDIUM ) && !cl_csm_force_no_csm_in_refractions.GetBool() )
		return;

	m_bCSMIsActive = true;
}

void CCascadeLightManager::DumpStatus()
{
	Msg( "CSM enabled: %i\n", cl_csm_enabled.GetBool() );
	Msg( "CSM Quality Mode: %i\n", cl_csm_qualitymode.GetInt() );
	Msg( "Render targets allocated: %i\n", m_bRenderTargetsAllocated );
	Msg( "Depth texture resolution: %i\n", m_nDepthTextureResolution );
	Msg( "Hardware config supportsCascadedShadowMapping: %i\n", g_pMaterialSystemHardwareConfig->SupportsCascadedShadowMapping() );
	Msg( "Hardware config supportsShadowDepthTextures: %i\n", g_pMaterialSystemHardwareConfig->SupportsShadowDepthTextures() );
	Msg( "Hardware config SupportsBilinearPCFSampling: %i\n", g_pMaterialSystemHardwareConfig->SupportsBilinearPCFSampling() );
	Msg( "Current actual CSM quality level (%i=highest, will be forced to 0 if HW doesn't support bilinear PCF): %i\n", CSMQUALITY_TOTAL_MODES, GetCSMQualityMode() );
	Msg( "env_cascade_light entity exists: %i\n", C_CascadeLight::Get() != NULL );
	if ( C_CascadeLight::Get() )
	{
		Msg( "env_cascade_light values:\n" );
		Msg( "Shadow direction: %f %f %f\n", C_CascadeLight::Get()->GetShadowDirection().x, C_CascadeLight::Get()->GetShadowDirection().y, C_CascadeLight::Get()->GetShadowDirection().z );
		Msg( "Light env shadow direction: %f %f %f\n", C_CascadeLight::Get()->GetEnvLightShadowDirection().x, C_CascadeLight::Get()->GetEnvLightShadowDirection().y, C_CascadeLight::Get()->GetEnvLightShadowDirection().z );
		Msg( "Use light env shadow angles: %u\n", C_CascadeLight::Get()->UseLightEnvAngles() );
		Msg( "Max shadow dist: %f\n", C_CascadeLight::Get()->GetMaxShadowDist() );
	}
}

void CC_CSM_Status( const CCommand& args )
{
	g_CascadeLightManager.DumpStatus();
}

static inline void SetCascadeRenderFlags( SunLightState_t &lightState, int nCascade, bool bWorld, bool bStaticProps, bool bEntities, bool bViewModels, bool bTranslucent )
{
	bool *pFlags = lightState.m_CascadeRenderFlags[nCascade];
	pFlags[0] = bWorld;
	pFlags[1] = bStaticProps;
	pFlags[2] = bEntities;
	pFlags[3] = bViewModels;
	pFlags[4] = bTranslucent;
}

bool CCascadeLightManager::InitRenderTargets()
{
	VPROF_BUDGET( "CCascadeLightManager::InitRenderTargets", VPROF_BUDGETGROUP_SHADOW_DEPTH_TEXTURING );
	
	CsmDbgMsg( "C_CascadeLight::InitRenderTargets\n" );

	ImageFormat dstFormat = g_pMaterialSystemHardwareConfig->GetCSMDepthTextureFormat_Low();	// Vendor-dependent depth texture format
	ImageFormat dstFormatStatic = g_pMaterialSystemHardwareConfig->GetCSMDepthTextureFormat_Low();
	if ( dstFormat == IMAGE_FORMAT_UNKNOWN || dstFormatStatic == IMAGE_FORMAT_UNKNOWN )
	{
		Msg( ">>>>>>>>>>>>>>>>>>>>>>>>> CSM Texture Formats Unkown <<<<<<<<<<<<<<<<<<<<<<< \n" );
	}

	if (
		!cl_csm_enabled.GetBool() ||
		!g_pMaterialSystemHardwareConfig->SupportsCascadedShadowMapping() ||
		!g_pMaterialSystemHardwareConfig->SupportsShadowDepthTextures() ||
		dstFormat == IMAGE_FORMAT_UNKNOWN || dstFormatStatic == IMAGE_FORMAT_UNKNOWN
		)
	{
		DeinitRenderTargets();

		cl_csm_enabled.SetValue( 0 );
		return false;
	}

	if ( m_bRenderTargetsAllocated )
		return true;
	
	m_bRenderTargetsAllocated = true;
			
	ImageFormat nullFormat = g_pMaterialSystemHardwareConfig->GetNullTextureFormat();			// Vendor-dependent null texture format (takes as little memory as possible)

	// Don't allow the shadow buffer render target's to get resized to always be <= the size of the backbuffer on the PC.
	// This allows us to use 1024x1024 or larger shadow depth buffers when 1024x768 backbuffers, for example.
	RenderTargetSizeMode_t sizeMode = RT_SIZE_NO_CHANGE;

	m_nCurRenderTargetQualityMode = GetCSMQualityMode();
	m_bUnknown993c = false;
	m_bUnknown993d = false;

#ifdef _MSC_VER
	int nCSMMode3 = 0;
	int nCSMMode0 = 0;
	int nCSMMode1 = 0;
	int nCSMMode2 = 0;
	int nMemoryUsage = cl_csm_memoryusage.GetInt();
#else
	int nMemoryUsage = cl_csm_memoryusage.GetInt();
	int nCSMMode = 0;
#endif

	SunLightState_t &curLightState = m_curState.m_CSMParallelSplit.GetLightState();
	SunLightState_t &viewModelLightState = m_curViewModelState.m_CSMParallelSplit.GetLightState();
	SunLightState_t &staticLightState = m_staticState.m_CSMParallelSplit.GetLightState();

	switch ( (int)m_nCurRenderTargetQualityMode )
	{
	case CSMQUALITY_VERY_LOW:
#ifdef _MSC_VER
		switch ( nMemoryUsage )
		{
		case 0:
			m_nDepthTextureResolution = 4;
			m_nUnknown10 = 2048;
			break;
		case 1:
			m_nDepthTextureResolution = 4;
			m_nUnknown10 = 4096;
			break;
		case 2:
			m_nDepthTextureResolution = 4;
			m_nUnknown10 = 4096;
			break;
		default:
			m_nDepthTextureResolution = 4;
			m_nUnknown10 = 2048;
			break;
		}
		m_nUnknown9938 = 0;
		nCSMMode3 = 0;
		m_nDepthTextureResolution = 4;
		m_nUnknown10 = 4096;
		m_bUnknown993c = true;
		m_bUnknown993d = false;
		nCSMMode0 = 0;
		nCSMMode1 = 0;
		nCSMMode2 = 0;
#else
		m_nDepthTextureResolution = 4;
		m_nUnknown10 = 4096;
		m_nUnknown9938 = 0;
		m_bUnknown993c = true;
		m_bUnknown993d = false;
#endif
		m_staticState.m_CSMParallelSplit.Init( 4096, 1, true );
		SetCascadeRenderFlags( staticLightState, 0, true, true, false, false, cl_csm_translucent_shadows.GetBool() );
		SetCascadeRenderFlags( staticLightState, 1, false, false, false, false, false );
		SetCascadeRenderFlags( staticLightState, 2, false, false, false, false, false );
		SetCascadeRenderFlags( staticLightState, 3, false, false, false, false, false );
		m_curState.m_CSMParallelSplit.Clear();
		m_curViewModelState.m_CSMParallelSplit.Clear();
		break;

	case CSMQUALITY_LOW:
		switch ( nMemoryUsage )
		{
		case 0:
			m_nDepthTextureResolution = 1024;
			m_nUnknown10 = 2048;
			break;
		case 1:
			m_nDepthTextureResolution = 1536;
			m_nUnknown10 = 2048;
			break;
		case 2:
			m_nDepthTextureResolution = 2048;
			m_nUnknown10 = 4096;
			break;
		default:
			m_nDepthTextureResolution = 1024;
			m_nUnknown10 = 2048;
			break;
		}
		m_nUnknown9938 = 1;
#ifdef _MSC_VER
		nCSMMode3 = 0;
#endif
		m_bUnknown993c = true;
		m_bUnknown993d = false;
#ifdef _MSC_VER
		nCSMMode0 = 0;
		nCSMMode1 = 0;
		nCSMMode2 = 0;
#endif
		m_staticState.m_CSMParallelSplit.Init( m_nUnknown10, 1, true );
		SetCascadeRenderFlags( staticLightState, 0, true, true, false, false, cl_csm_translucent_shadows.GetBool() );
		SetCascadeRenderFlags( staticLightState, 1, false, false, false, false, false );
		SetCascadeRenderFlags( staticLightState, 2, false, false, false, false, false );
		SetCascadeRenderFlags( staticLightState, 3, false, false, false, false, false );
		m_curState.m_CSMParallelSplit.Init( m_nDepthTextureResolution, 1, false );
		SetCascadeRenderFlags( curLightState, 0, false, false, true, false, false );
		SetCascadeRenderFlags( curLightState, 1, false, false, false, false, false );
		SetCascadeRenderFlags( curLightState, 2, false, false, false, false, false );
		SetCascadeRenderFlags( curLightState, 3, false, false, false, false, false );
		m_curViewModelState.m_CSMParallelSplit.Clear();
		break;

	case CSMQUALITY_MEDIUM:
		switch ( nMemoryUsage )
		{
		case 0:
			m_nDepthTextureResolution = 1024;
			m_nUnknown10 = 2048;
			break;
		case 1:
			m_nDepthTextureResolution = 1536;
			m_nUnknown10 = 2048;
			break;
		case 2:
			m_nDepthTextureResolution = 2048;
			m_nUnknown10 = 4096;
			break;
		default:
			m_nDepthTextureResolution = 1024;
			m_nUnknown10 = 2048;
			break;
		}
		m_nUnknown9938 = 1;
		m_bUnknown993c = true;
		m_bUnknown993d = false;
#ifdef _MSC_VER
		nCSMMode3 = 2;
		nCSMMode0 = 2;
		nCSMMode1 = 2;
		nCSMMode2 = 2;
#endif
		m_staticState.m_CSMParallelSplit.Init( m_nUnknown10, 1, true );
		SetCascadeRenderFlags( staticLightState, 0, true, true, false, false, cl_csm_translucent_shadows.GetBool() );
		SetCascadeRenderFlags( staticLightState, 1, false, false, false, false, false );
		SetCascadeRenderFlags( staticLightState, 2, false, false, false, false, false );
		SetCascadeRenderFlags( staticLightState, 3, false, false, false, false, false );
		m_curState.m_CSMParallelSplit.Init( m_nDepthTextureResolution, 1, false );
		SetCascadeRenderFlags( curLightState, 0, false, false, true, false, false );
		SetCascadeRenderFlags( curLightState, 1, false, false, false, false, false );
		SetCascadeRenderFlags( curLightState, 2, false, false, false, false, false );
		SetCascadeRenderFlags( curLightState, 3, false, false, false, false, false );
		m_curViewModelState.m_CSMParallelSplit.Clear();
#ifndef _MSC_VER
		nCSMMode = 2;
#endif
		break;

	case CSMQUALITY_HIGH:
		switch ( nMemoryUsage )
		{
		case 0:
			m_nDepthTextureResolution = 1536;
			m_nUnknown10 = 2048;
			break;
		case 1:
			m_nDepthTextureResolution = 2048;
			m_nUnknown10 = 4096;
			break;
		case 2:
			m_nDepthTextureResolution = 4096;
			m_nUnknown10 = 4096;
			break;
		default:
			m_nDepthTextureResolution = 1024;
			m_nUnknown10 = 2048;
			break;
		}
		m_nUnknown9938 = 4;
		m_bUnknown993c = true;
		m_bUnknown993d = true;
#ifdef _MSC_VER
		nCSMMode3 = 2;
		nCSMMode0 = 2;
		nCSMMode1 = 2;
		nCSMMode2 = 2;
#endif
		m_staticState.m_CSMParallelSplit.Init( m_nUnknown10, 1, true );
		SetCascadeRenderFlags( staticLightState, 0, true, true, false, false, cl_csm_translucent_shadows.GetBool() );
		SetCascadeRenderFlags( staticLightState, 1, false, false, false, false, false );
		SetCascadeRenderFlags( staticLightState, 2, false, false, false, false, false );
		SetCascadeRenderFlags( staticLightState, 3, false, false, false, false, false );
		m_curState.m_CSMParallelSplit.Init( m_nDepthTextureResolution / 2, MAX_SUN_LIGHT_SHADOW_CASCADE_SIZE, false );
		SetCascadeRenderFlags( curLightState, 0, false, true, true, false, cl_csm_translucent_shadows.GetBool() );
		SetCascadeRenderFlags( curLightState, 1, false, true, true, false, cl_csm_translucent_shadows.GetBool() );
		SetCascadeRenderFlags( curLightState, 2, false, false, true, false, false );
		SetCascadeRenderFlags( curLightState, 3, false, false, false, false, false );
		m_curViewModelState.m_CSMParallelSplit.Init( m_nDepthTextureResolution / 2, MAX_SUN_LIGHT_SHADOW_CASCADE_SIZE, false );
		SetCascadeRenderFlags( viewModelLightState, 0, true, false, false, true, cl_csm_translucent_shadows.GetBool() );
		SetCascadeRenderFlags( viewModelLightState, 1, false, false, false, false, false );
		SetCascadeRenderFlags( viewModelLightState, 2, false, false, false, false, false );
		SetCascadeRenderFlags( viewModelLightState, 3, false, false, false, false, false );
#ifndef _MSC_VER
		nCSMMode = 2;
#endif
		break;

	case 4:
		switch ( nMemoryUsage )
		{
		case 0:
			m_nDepthTextureResolution = 1536;
			m_nUnknown10 = 0;
			break;
		case 1:
			m_nDepthTextureResolution = 2048;
			m_nUnknown10 = 0;
			break;
		case 2:
			m_nDepthTextureResolution = 4096;
			m_nUnknown10 = 0;
			break;
		default:
			m_nDepthTextureResolution = 1024;
			m_nUnknown10 = 2048;
			break;
		}
		m_nUnknown9938 = 4;
		m_bUnknown993c = false;
		m_bUnknown993d = true;
#ifdef _MSC_VER
		nCSMMode3 = 2;
		nCSMMode0 = 2;
		nCSMMode1 = 2;
		nCSMMode2 = 2;
#endif
		m_staticState.m_CSMParallelSplit.Clear();
		m_curState.m_CSMParallelSplit.Init( m_nDepthTextureResolution / 2, MAX_SUN_LIGHT_SHADOW_CASCADE_SIZE, false );
		SetCascadeRenderFlags( curLightState, 0, true, true, true, false, cl_csm_translucent_shadows.GetBool() );
		SetCascadeRenderFlags( curLightState, 1, true, true, true, false, cl_csm_translucent_shadows.GetBool() );
		SetCascadeRenderFlags( curLightState, 2, true, true, true, false, cl_csm_translucent_shadows.GetBool() );
		SetCascadeRenderFlags( curLightState, 3, false, false, false, false, false );
		m_curViewModelState.m_CSMParallelSplit.Init( m_nDepthTextureResolution / 2, MAX_SUN_LIGHT_SHADOW_CASCADE_SIZE, false );
		SetCascadeRenderFlags( viewModelLightState, 0, true, true, true, true, cl_csm_translucent_shadows.GetBool() );
		SetCascadeRenderFlags( viewModelLightState, 1, false, false, false, false, false );
		SetCascadeRenderFlags( viewModelLightState, 2, false, false, false, false, false );
		SetCascadeRenderFlags( viewModelLightState, 3, false, false, false, false, false );
#ifndef _MSC_VER
		nCSMMode = 2;
#endif
		break;

	default:
		break;
	}

	materials->BeginRenderTargetAllocation();

	m_DummyColorTexture.InitRenderTarget( m_nDepthTextureResolution, m_nDepthTextureResolution, sizeMode, nullFormat, 
		MATERIAL_RT_DEPTH_NONE, false, "_rt_CSMShadowDummy" );
	if ( m_nUnknown9938 > 0 )
	{
		m_ShadowDepthTexture.InitRenderTarget( m_nDepthTextureResolution, m_nDepthTextureResolution, sizeMode, dstFormat, 
			MATERIAL_RT_DEPTH_NONE, false, "_rt_CSMShadowDepth" );
	}
	if ( m_bUnknown993c || cl_csm_cascade_static_force_on.GetBool() )
	{
		m_ShadowDepthTextureStatic.InitRenderTarget( m_nUnknown10, m_nUnknown10, sizeMode, dstFormatStatic, 
			MATERIAL_RT_DEPTH_NONE, false, "_rt_CSMShadowDepthStatic" );
	}

	KeyValues *pVMTKeyValues = new KeyValues( "csmshadowbuffer" );
	pVMTKeyValues->SetInt( "$STATIC", 0 );
	pVMTKeyValues->SetInt( "$VIEWMODEL", 0 );
	pVMTKeyValues->SetInt( "$ENABLE_BLEND", 1 );
#ifdef _MSC_VER
	pVMTKeyValues->SetInt( "$CSM_MODE", nCSMMode0 );
#else
	pVMTKeyValues->SetInt( "$CSM_MODE", nCSMMode );
#endif
	m_pMaterials[0] = g_pMaterialSystem->FindProceduralMaterial( "__csmshadowbuffer001", TEXTURE_GROUP_OTHER, pVMTKeyValues );
	m_pMaterials[0]->IncrementReferenceCount();

	pVMTKeyValues = new KeyValues( "csmshadowbuffer" );
	pVMTKeyValues->SetInt( "$STATIC", 1 );
	pVMTKeyValues->SetInt( "$VIEWMODEL", 0 );
	pVMTKeyValues->SetInt( "$ENABLE_BLEND", 0 );
#ifdef _MSC_VER
	pVMTKeyValues->SetInt( "$CSM_MODE", nCSMMode3 );
#else
	pVMTKeyValues->SetInt( "$CSM_MODE", nCSMMode );
#endif
	m_pMaterials[3] = g_pMaterialSystem->FindProceduralMaterial( "__csmshadowbuffer100", TEXTURE_GROUP_OTHER, pVMTKeyValues );
	m_pMaterials[3]->IncrementReferenceCount();

	pVMTKeyValues = new KeyValues( "csmshadowbuffer" );
	pVMTKeyValues->SetInt( "$STATIC", 0 );
	pVMTKeyValues->SetInt( "$VIEWMODEL", 1 );
	pVMTKeyValues->SetInt( "$ENABLE_BLEND", 0 );
#ifdef _MSC_VER
	pVMTKeyValues->SetInt( "$CSM_MODE", nCSMMode1 );
#else
	pVMTKeyValues->SetInt( "$CSM_MODE", nCSMMode );
#endif
	m_pMaterials[1] = g_pMaterialSystem->FindProceduralMaterial( "__csmshadowbuffer010", TEXTURE_GROUP_OTHER, pVMTKeyValues );
	m_pMaterials[1]->IncrementReferenceCount();

	pVMTKeyValues = new KeyValues( "csmshadowbuffer" );
	pVMTKeyValues->SetInt( "$STATIC", 0 );
	pVMTKeyValues->SetInt( "$VIEWMODEL", 1 );
	pVMTKeyValues->SetInt( "$ENABLE_BLEND", 1 );
#ifdef _MSC_VER
	pVMTKeyValues->SetInt( "$CSM_MODE", nCSMMode2 );
#else
	pVMTKeyValues->SetInt( "$CSM_MODE", nCSMMode );
#endif
	m_pMaterials[2] = g_pMaterialSystem->FindProceduralMaterial( "__csmshadowbuffer011", TEXTURE_GROUP_OTHER, pVMTKeyValues );
	m_pMaterials[2]->IncrementReferenceCount();

	pVMTKeyValues = new KeyValues( "depthCopy" );
	pVMTKeyValues->SetInt( "$WRITE_COLOR_MODE", 1 );
	m_pMaterials[4] = g_pMaterialSystem->FindProceduralMaterial( "__depthCopy1", TEXTURE_GROUP_OTHER, pVMTKeyValues );
	m_pMaterials[4]->IncrementReferenceCount();

	{
		int nBackBufferWidth, nBackBufferHeight;
		materials->GetBackBufferDimensions( nBackBufferWidth, nBackBufferHeight );
		ImageFormat shadowBufferFormat = materials->GetGbuffer_DepthRT_16();
		m_ShadowBufferTexture.Init( materials->CreateNamedRenderTargetTextureEx2( "_rt_CSMShadowBuffer", nBackBufferWidth, nBackBufferHeight, RT_SIZE_FULL_FRAME_BUFFER,
			shadowBufferFormat, MATERIAL_RT_DEPTH_SEPARATE, TEXTUREFLAGS_CLAMPS | TEXTUREFLAGS_CLAMPT, CREATERENDERTARGETFLAGS_NOEDRAM ) );
	}

	materials->EndRenderTargetAllocation();

	if ( !m_DummyColorTexture.IsValid() )
	{
		DeinitRenderTargets();

		cl_csm_enabled.SetValue(0);
		
		return false;
	}

	V_memset( &m_flRotX, 0, sizeof( m_flRotX ) );
	V_memset( &m_flRotY, 0, sizeof( m_flRotY ) );

	m_bStaticCacheDirty = true;

	return true;
}

CSMQualityMode_t CCascadeLightManager::GetCSMQualityMode()
{
	ConVarRef mat_unlock_gfx_highend_unsupported( "mat_unlock_gfx_highend_unsupported" );

	if ( !g_pMaterialSystemHardwareConfig->SupportsBilinearPCFSampling() )
	{
		// DX9-class ATI cards: always using VERY_LOW, because the PCF sampling shader has hardcoded knowledge of the shadow depth texture's res
		return CSMQUALITY_VERY_LOW;
	}

	int nQualityMode = cl_csm_qualitymode.GetInt();
	if ( !mat_unlock_gfx_highend_unsupported.GetBool() )
		nQualityMode = clamp( (float)nQualityMode, 0.0f, 3.0f );
	else
		nQualityMode = clamp( nQualityMode, 0, 4 );

	if ( nQualityMode != cl_csm_qualitymode.GetInt() )
		cl_csm_qualitymode.SetValue( nQualityMode );

	if ( nQualityMode > materials->GetCurrentConfigForVideoCard().m_nUnknown1 )
	{
		nQualityMode = materials->GetCurrentConfigForVideoCard().m_nUnknown1;
		cl_csm_qualitymode.SetValue( nQualityMode );
	}

	return (CSMQualityMode_t)nQualityMode;
}
