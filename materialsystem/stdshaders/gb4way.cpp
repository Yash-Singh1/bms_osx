//========= Copyright Valve Corporation, All rights reserved. ============//
//
// Purpose: Crowbar G-buffer path for Lightmapped_4WayBlend (GB4way shaders).
//
//=============================================================================

#include "BaseVSShader.h"
#include "lightmapped_4wayblend_dx9_helper.h"

static ConVar mat_fullbright( "mat_fullbright", "0", FCVAR_CHEAT );
#include "bms_shader_convars.h"

#include "GB4way_vs30.inc"
#include "GB4way_ps30.inc"
#include "GB4way_ps30_togl.inc"
#include "GB4way_GBuffer_vs30.inc"
#include "GB4way_GBuffer_ps30.inc"
#include "GB4way_GBuffer_ps30_togl.inc"
#include "gb4way_linux_ps30.inc"

// NOTE: This has to be the last file included!
#include "tier0/memdbgon.h"

void DrawGB4Way_GBuffer( CBaseVSShader *pShader, IMaterialVar** params, IShaderDynamicAPI *pShaderAPI, IShaderShadow* pShaderShadow,
						 Lightmapped_4WayBlend_DX9_Vars_t &info, CBasePerMaterialContextData **pContextDataPtr )
{
	CLightmapped_4WayBlend_DX9_Context *pContextData = reinterpret_cast< CLightmapped_4WayBlend_DX9_Context *> ( *pContextDataPtr );

	if ( pShaderShadow || ( ! pContextData ) || pContextData->m_bMaterialVarsChanged )
	{
		bool bNeedRegenStaticCmds = (! pContextData ) || pShaderShadow;

		if ( ! pContextData )								// make sure allocated
		{
			pContextData = new CLightmapped_4WayBlend_DX9_Context;
			*pContextDataPtr = pContextData;

			pContextData->m_bTexturedPolys = ( mat_perf_test_shader.GetInt() == 4 );

			int nMinimalMode = ( r_4way_minimal_mode_override.GetInt() == -1 ) ? r_4way_minimal_mode.GetBool() : r_4way_minimal_mode_override.GetInt();
			pContextData->m_bForceMinimal = pContextData->m_bTexturedPolys || nMinimalMode >= 1 || mat_perf_test_shader.GetInt() == 1 || mat_perf_test_shader.GetInt() == 3;
			pContextData->m_bForceSingleBump = !pContextData->m_bForceMinimal && r_4way_force_single_bump.GetBool();

			pContextData->m_bOnePixelTextures = ( mat_perf_test_shader.GetInt() == 2 || mat_perf_test_shader.GetInt() == 3 );
		}

		int nSpecMode = !pContextData->m_bForceMinimal ? GetIntParam( info.m_nSpecmapMode, params ) : 0;
		bool bHasSpecMap = nSpecMode && ( info.m_nSpecmapTexture != -1 ) && params[info.m_nSpecmapTexture]->IsTexture();
		bool bShouldUseBump = ( !pContextData->m_bForceMinimal && g_pConfig->UseBumpmapping() ) || ( params[info.m_nForceBumpEnable]->GetIntValue() != 0 );
		bool hasBump = params[info.m_nBumpmap]->IsTexture() && bShouldUseBump;
		bool hasSSBump = hasBump && ( info.m_nSelfShadowedBumpFlag != -1 ) && ( params[info.m_nSelfShadowedBumpFlag]->GetIntValue() );
		bool hasBump2 = params[info.m_nBasenormalmap2]->IsDefined() && hasBump && !pContextData->m_bForceSingleBump;
		bool hasBump3 = params[info.m_nBasenormalmap3]->IsDefined() && hasBump && hasBump2;
		bool hasBump4 = params[info.m_nBasenormalmap4]->IsDefined() && hasBump && hasBump3;

		if ( hasBump )
		{
			if ( !hasBump2 )
			{
				pContextData->m_bForceSingleBump = true;
			}
		}
		else
		{
			pContextData->m_bForceMinimal = true;
			pContextData->m_bForceSingleBump = false;
		}

		bool bFullBlend = !pContextData->m_bForceMinimal && !pContextData->m_bForceSingleBump && params[info.m_nBaseTexture]->IsTexture();

		pContextData->m_bFullyOpaque = true;
		pContextData->m_bFullyOpaqueWithoutAlphaTest = true;

		if ( pShaderShadow || bNeedRegenStaticCmds )
		{
			bool hasVertexColor = IS_FLAG_SET( MATERIAL_VAR_VERTEXCOLOR );
			bool bSeamlessMapping = ( ( info.m_nSeamlessMappingScale != -1 ) && 
									  ( params[info.m_nSeamlessMappingScale]->GetFloatValue() != 0.0 ) );

			if ( pShaderShadow && !pContextData->m_bForceMinimal )
			{
				pShaderShadow->EnableTexture( SHADER_SAMPLER0, true );
				if ( !pContextData->m_bForceSingleBump )
				{
					pShaderShadow->EnableTexture( SHADER_SAMPLER1, true );
					pShaderShadow->EnableTexture( SHADER_SAMPLER2, true );
					pShaderShadow->EnableTexture( SHADER_SAMPLER3, true );
					pShaderShadow->EnableTexture( SHADER_SAMPLER4, true );
					pShaderShadow->EnableSRGBRead( SHADER_SAMPLER4, true );
					pShaderShadow->EnableTexture( SHADER_SAMPLER5, true );
					pShaderShadow->EnableSRGBRead( SHADER_SAMPLER5, true );
					pShaderShadow->EnableTexture( SHADER_SAMPLER6, true );
					pShaderShadow->EnableSRGBRead( SHADER_SAMPLER6, true );
					pShaderShadow->EnableTexture( SHADER_SAMPLER7, true );
					pShaderShadow->EnableSRGBRead( SHADER_SAMPLER7, true );
				}
				if ( bHasSpecMap )
				{
					pShaderShadow->EnableTexture( SHADER_SAMPLER8, true );
					pShaderShadow->EnableSRGBRead( SHADER_SAMPLER8, false );
				}
			}

			if ( bNeedRegenStaticCmds )
			{
				pContextData->ResetStaticCmds();
				CCommandBufferBuilder< CFixedCommandStorageBuffer< 5000 > > staticCmdsBuf;

				staticCmdsBuf.SetVertexShaderConstant4( VERTEX_SHADER_SHADER_SPECIFIC_CONST_0,
					bSeamlessMapping ? params[info.m_nSeamlessMappingScale]->GetFloatValue() : 0.0f, ( int )hasVertexColor, 0.0f, 0.0f );
				staticCmdsBuf.End();
				// now, copy buf
				pContextData->m_pStaticCmds = new uint8[staticCmdsBuf.Size()];
				memcpy( pContextData->m_pStaticCmds, staticCmdsBuf.Base(), staticCmdsBuf.Size() );
			}

			if ( pShaderShadow )
			{
				unsigned int flags = VERTEX_POSITION | VERTEX_NORMAL | VERTEX_TANGENT_S | VERTEX_TANGENT_T;
				if ( hasVertexColor )
				{
					flags |= VERTEX_COLOR;
				}
				flags |= VERTEX_SPECULAR;
				pShaderShadow->VertexShaderVertexFormat( flags, 1, 0, 0 );

				DECLARE_STATIC_VERTEX_SHADER( gb4way_gbuffer_vs30 );
				SET_STATIC_VERTEX_SHADER_COMBO( MINIMAL_MODE, ( ( int ) pContextData->m_bForceMinimal ) );
				SET_STATIC_VERTEX_SHADER_COMBO( FORCE_SINLGE_BUMP, ( ( int ) pContextData->m_bForceSingleBump ) );
				SET_STATIC_VERTEX_SHADER_COMBO( SEAMLESS, ( ( int ) bSeamlessMapping ) );
				SET_STATIC_VERTEX_SHADER( gb4way_gbuffer_vs30 );

#if defined( DX_TO_GL_ABSTRACTION )
				DECLARE_STATIC_PIXEL_SHADER( gb4way_gbuffer_ps30_togl );
#else
				DECLARE_STATIC_PIXEL_SHADER( gb4way_gbuffer_ps30 );
#endif
				SET_STATIC_PIXEL_SHADER_COMBO( NEW_SPECMAP, bHasSpecMap ? nSpecMode : 0 );
				SET_STATIC_PIXEL_SHADER_COMBO( MINIMAL_MODE, ( ( int ) pContextData->m_bForceMinimal ) );
				SET_STATIC_PIXEL_SHADER_COMBO( FORCE_SINLGE_BUMP, ( ( int ) pContextData->m_bForceSingleBump ) );
				SET_STATIC_PIXEL_SHADER_COMBO( SEAMLESS, ( ( int ) bSeamlessMapping ) );
#if defined( DX_TO_GL_ABSTRACTION )
				SET_STATIC_PIXEL_SHADER( gb4way_gbuffer_ps30_togl );
#else
				SET_STATIC_PIXEL_SHADER( gb4way_gbuffer_ps30 );
#endif

				pShaderShadow->EnableAlphaWrites( false );
				pShaderShadow->EnableSRGBWrite( false );
			}
		}

		if ( pShaderAPI && ( pContextData->m_bMaterialVarsChanged ) )
		{
			// need to regenerate the semistatic cmds
			pContextData->m_SemiStaticCmdsOut.Reset();
			pContextData->m_bMaterialVarsChanged = false;

			if ( bFullBlend )
			{
				float vBlendParams[32];
				memset( vBlendParams, 0, sizeof( vBlendParams ) );
				if ( info.m_nTexture2uvScale != -1 )
				{
					params[ info.m_nTexture2uvScale ]->GetVecValue( &vBlendParams[ 0 ], 2 );
				}
				if ( info.m_nTexture3uvScale != -1 )
				{
					params[ info.m_nTexture3uvScale ]->GetVecValue( &vBlendParams[ 2 ], 2 );
				}
				vBlendParams[ 4 ] = clamp( GetFloatParam( info.m_nTexture4BlendStart, params, 0.0f ), 0.0f, 1.0f );
				vBlendParams[ 5 ] = clamp( GetFloatParam( info.m_nTexture4BlendEnd, params, 1.0f ), 0.0f, 1.0f );
				if ( info.m_nTexture4uvScale != -1 )
				{
					params[ info.m_nTexture4uvScale ]->GetVecValue( &vBlendParams[ 6 ], 2 );
				}
				else
				{
					vBlendParams[ 6 ] = 1.0f;
					vBlendParams[ 7 ] = 1.0f;
				}

				vBlendParams[ 8 ] = clamp( GetFloatParam( info.m_nTexture1LumStart, params, 0.0f ), 0.0f, 1.0f );
				vBlendParams[ 9 ] = clamp( GetFloatParam( info.m_nTexture1LumEnd, params, 1.0f ), 0.0f, 1.0f );
				vBlendParams[ 10 ] = clamp( GetFloatParam( info.m_nTexture2LumStart, params, 0.0f ), 0.0f, 1.0f );
				vBlendParams[ 11 ] = clamp( GetFloatParam( info.m_nTexture2LumEnd, params, 1.0f ), 0.0f, 1.0f );
				vBlendParams[ 12 ] = clamp( GetFloatParam( info.m_nTexture3LumStart, params, 0.0f ), 0.0f, 1.0f );
				vBlendParams[ 13 ] = clamp( GetFloatParam( info.m_nTexture3LumEnd, params, 1.0f ), 0.0f, 1.0f );
				vBlendParams[ 14 ] = clamp( GetFloatParam( info.m_nTexture4LumStart, params, 0.0f ), 0.0f, 1.0f );
				vBlendParams[ 15 ] = clamp( GetFloatParam( info.m_nTexture4LumEnd, params, 1.0f ), 0.0f, 1.0f );

				vBlendParams[ 16 ] = clamp( GetFloatParam( info.m_nLumBlendFactor2, params, 1.0f ), 0.0f, 1.0f );
				vBlendParams[ 17 ] = clamp( GetFloatParam( info.m_nLumBlendFactor3, params, 1.0f ), 0.0f, 1.0f );
				vBlendParams[ 18 ] = clamp( GetFloatParam( info.m_nLumBlendFactor4, params, 1.0f ), 0.0f, 1.0f );

				vBlendParams[ 20 ] = clamp( GetFloatParam( info.m_nTexture2BlendStart, params, 0.0f ), 0.0f, 1.0f );
				vBlendParams[ 21 ] = clamp( GetFloatParam( info.m_nTexture2BlendEnd, params, 1.0f ), 0.0f, 1.0f );
				vBlendParams[ 22 ] = clamp( GetFloatParam( info.m_nTexture3BlendStart, params, 0.0f ), 0.0f, 1.0f );
				vBlendParams[ 23 ] = clamp( GetFloatParam( info.m_nTexture3BlendEnd, params, 1.0f ), 0.0f, 1.0f );

				vBlendParams[ 24 ] = hasSSBump ? 2 : hasBump;
				vBlendParams[ 25 ] = GetIntParam( info.m_nTexture3BlendMode, params );
				vBlendParams[ 26 ] = GetIntParam( info.m_nTexture4BlendMode, params );

				if ( info.m_nSpecularcolor != -1 )
				{
					params[ info.m_nSpecularcolor ]->GetVecValue( &vBlendParams[ 28 ], 3 );
				}
				if ( info.m_nSpeculargloss != -1 )
				{
					vBlendParams[ 31 ] = params[ info.m_nSpeculargloss ]->GetFloatValue();
				}
				pContextData->m_SemiStaticCmdsOut.SetPixelShaderConstant( 0, vBlendParams, 8 );

				if ( pContextData->m_bOnePixelTextures )
				{
					pContextData->m_SemiStaticCmdsOut.BindStandardTexture( SHADER_SAMPLER4, TEXTURE_WHITE );
					pContextData->m_SemiStaticCmdsOut.BindStandardTexture( SHADER_SAMPLER5, TEXTURE_WHITE );
					pContextData->m_SemiStaticCmdsOut.BindStandardTexture( SHADER_SAMPLER6, TEXTURE_WHITE );
					pContextData->m_SemiStaticCmdsOut.BindStandardTexture( SHADER_SAMPLER7, TEXTURE_WHITE );
				}
				else
				{
					pContextData->m_SemiStaticCmdsOut.BindTexture( pShader, SHADER_SAMPLER4, info.m_nBaseTexture, info.m_nBaseTextureFrame );
					pContextData->m_SemiStaticCmdsOut.BindTexture( pShader, SHADER_SAMPLER5, info.m_nBaseTexture2, info.m_nBaseTexture2Frame );
					pContextData->m_SemiStaticCmdsOut.BindTexture( pShader, SHADER_SAMPLER6, info.m_nBaseTexture3, info.m_nBaseTexture3Frame );
					pContextData->m_SemiStaticCmdsOut.BindTexture( pShader, SHADER_SAMPLER7, info.m_nBaseTexture4, info.m_nBaseTexture4Frame );
				}
			}
			else
			{
				pContextData->m_SemiStaticCmdsOut.SetPixelShaderConstant4( 0, hasSSBump ? 2 : hasBump, 0.0f, 0.0f, 0.0f );
			}

			if ( hasBump )
			{
				if ( pContextData->m_bOnePixelTextures )
				{
					pContextData->m_SemiStaticCmdsOut.BindStandardTexture( SHADER_SAMPLER0, TEXTURE_NORMALMAP_FLAT );
					if ( !pContextData->m_bForceSingleBump )
					{
						if ( hasBump2 )
							pContextData->m_SemiStaticCmdsOut.BindStandardTexture( SHADER_SAMPLER1, TEXTURE_NORMALMAP_FLAT );
						if ( hasBump3 )
							pContextData->m_SemiStaticCmdsOut.BindStandardTexture( SHADER_SAMPLER2, TEXTURE_NORMALMAP_FLAT );
						if ( hasBump4 )
							pContextData->m_SemiStaticCmdsOut.BindStandardTexture( SHADER_SAMPLER3, TEXTURE_NORMALMAP_FLAT );
					}
				}
				else
				{
					pContextData->m_SemiStaticCmdsOut.BindTexture( pShader, SHADER_SAMPLER0, info.m_nBumpmap, info.m_nBumpFrame );
					if ( !pContextData->m_bForceSingleBump )
					{
						if ( hasBump2 )
							pContextData->m_SemiStaticCmdsOut.BindTexture( pShader, SHADER_SAMPLER1, info.m_nBasenormalmap2, info.m_nBasenormalmap2frame );
						if ( hasBump3 )
							pContextData->m_SemiStaticCmdsOut.BindTexture( pShader, SHADER_SAMPLER2, info.m_nBasenormalmap3, info.m_nBasenormalmap3frame );
						if ( hasBump4 )
							pContextData->m_SemiStaticCmdsOut.BindTexture( pShader, SHADER_SAMPLER3, info.m_nBasenormalmap4, info.m_nBasenormalmap4frame );
					}
				}
			}

			if ( bHasSpecMap )
			{
				if ( pContextData->m_bOnePixelTextures )
				{
					pContextData->m_SemiStaticCmdsOut.BindStandardTexture( SHADER_SAMPLER8, TEXTURE_WHITE );
				}
				else
				{
					pContextData->m_SemiStaticCmdsOut.BindTexture( pShader, SHADER_SAMPLER8, info.m_nSpecmapTexture, -1 );
				}
			}

			pContextData->m_SemiStaticCmdsOut.End();
		}
	}
	DYNAMIC_STATE
	{
		CCommandBufferBuilder< CFixedCommandStorageBuffer< 1000 > > DynamicCmdsOut;
		DynamicCmdsOut.Call( pContextData->m_pStaticCmds );
		DynamicCmdsOut.Call( pContextData->m_SemiStaticCmdsOut.Base() );

		DECLARE_DYNAMIC_VERTEX_SHADER( gb4way_gbuffer_vs30 );
		SET_DYNAMIC_VERTEX_SHADER_CMD( DynamicCmdsOut, gb4way_gbuffer_vs30 );

		int nGbufferQuality = pShaderAPI->GetGBuffer_QualityLevel();

#if defined( DX_TO_GL_ABSTRACTION )
		DECLARE_DYNAMIC_PIXEL_SHADER( gb4way_gbuffer_ps30_togl );
#else
		DECLARE_DYNAMIC_PIXEL_SHADER( gb4way_gbuffer_ps30 );
#endif
		SET_DYNAMIC_PIXEL_SHADER_COMBO( GBUFFER_QUALITY, nGbufferQuality );
#if defined( DX_TO_GL_ABSTRACTION )
		SET_DYNAMIC_PIXEL_SHADER_CMD( DynamicCmdsOut, gb4way_gbuffer_ps30_togl );
#else
		SET_DYNAMIC_PIXEL_SHADER_CMD( DynamicCmdsOut, gb4way_gbuffer_ps30 );
#endif

		DynamicCmdsOut.End();
		pShaderAPI->ExecuteCommandBuffer( DynamicCmdsOut.Base() );
	}
	pShader->Draw();
}

void DrawGB4Way( CBaseVSShader *pShader, IMaterialVar** params, IShaderDynamicAPI *pShaderAPI, IShaderShadow* pShaderShadow,
				 Lightmapped_4WayBlend_DX9_Vars_t &info, int nGBufferMode, CBasePerMaterialContextData **pContextDataPtr )
{
	CLightmapped_4WayBlend_DX9_Context *pContextData = reinterpret_cast< CLightmapped_4WayBlend_DX9_Context *> ( *pContextDataPtr );

	if ( pShaderShadow || ( ! pContextData ) || pContextData->m_bMaterialVarsChanged )
	{
		bool hasBaseTexture = params[info.m_nBaseTexture]->IsTexture();
		bool bNeedRegenStaticCmds = (! pContextData ) || pShaderShadow;

		if ( ! pContextData )								// make sure allocated
		{
			pContextData = new CLightmapped_4WayBlend_DX9_Context;
			*pContextDataPtr = pContextData;

			pContextData->m_bTexturedPolys = ( mat_perf_test_shader.GetInt() == 4 );

#ifdef _MSC_VER
			bool bFastNormals = ( r_4way_use_fast_normals_override.GetInt() == -1 ) ? r_4way_use_fast_normals.GetBool() : ( r_4way_use_fast_normals_override.GetInt() == 1 );
			int nMinimalMode = ( r_4way_minimal_mode_override.GetInt() == -1 ) ? r_4way_minimal_mode.GetBool() : r_4way_minimal_mode_override.GetInt();
			pContextData->m_bForceMinimal = pContextData->m_bTexturedPolys || nMinimalMode >= 2 || mat_perf_test_shader.GetInt() == 1 || mat_perf_test_shader.GetInt() == 3;
			pContextData->m_bForceSingleBump = !pContextData->m_bForceMinimal && r_4way_force_single_bump.GetBool();
			pContextData->m_bFastnormalHack = !pContextData->m_bForceMinimal && bFastNormals;
#else
			int nFastNormals = ( r_4way_use_fast_normals_override.GetInt() == -1 ) ? r_4way_use_fast_normals.GetBool() : r_4way_use_fast_normals_override.GetInt();
			NOTE_UNUSED( nFastNormals );
			int nMinimalMode = ( r_4way_minimal_mode_override.GetInt() == -1 ) ? r_4way_minimal_mode.GetBool() : r_4way_minimal_mode_override.GetInt();
			pContextData->m_bForceMinimal = pContextData->m_bTexturedPolys || nMinimalMode >= 2 || mat_perf_test_shader.GetInt() == 1 || mat_perf_test_shader.GetInt() == 3;
			pContextData->m_bForceSingleBump = !pContextData->m_bForceMinimal && r_4way_force_single_bump.GetBool();
			pContextData->m_bFastnormalHack = false;
#endif

			pContextData->m_bOnePixelTextures = ( mat_perf_test_shader.GetInt() == 2 || mat_perf_test_shader.GetInt() == 3 );
		}

		bool bSeamlessMapping = ( ( info.m_nSeamlessMappingScale != -1 ) && 
								  ( params[info.m_nSeamlessMappingScale]->GetFloatValue() != 0.0 ) );

		int nDetailBlendMode = GetIntParam( info.m_nDetailTextureCombineMode, params );
		if ( nDetailBlendMode == 10 || bSeamlessMapping || pContextData->m_bForceMinimal || pContextData->m_bTexturedPolys )
		{
			nDetailBlendMode = DETAIL_BLEND_MODE_NONE;
		}
#ifdef _MSC_VER
		int nSpecMode = ( !pContextData->m_bForceMinimal && info.m_nSpecmapMode != -1 ) ? params[info.m_nSpecmapMode]->GetIntValue() : 0;
		bool bHasSpecMap = ( nSpecMode != 0 ) && IsTextureSet( info.m_nSpecmapTexture, params );
		int nMossMode = ( !pContextData->m_bForceMinimal && info.m_nMossEnable != -1 ) ? params[info.m_nMossEnable]->GetIntValue() : 0;
		bool bHasMoss = ( nMossMode != 0 ) && IsTextureSet( info.m_nMossTexture, params );
#else
		int nSpecMode = ( !pContextData->m_bForceMinimal && info.m_nSpecmapMode != -1 ) ? params[info.m_nSpecmapMode]->GetIntValue() : 0;
		bool bHasSpecMap = ( nSpecMode != 0 ) && IsTextureSet( info.m_nSpecmapTexture, params );
		int nMossMode = ( !pContextData->m_bForceMinimal && info.m_nMossEnable != -1 ) ? params[info.m_nMossEnable]->GetIntValue() : 0;
		bool bHasMoss = ( nMossMode != 0 ) && IsTextureSet( info.m_nMossTexture, params );
#endif

		bool bShouldUseBump = ( !pContextData->m_bForceMinimal && g_pConfig->UseBumpmapping() ) || ( params[info.m_nForceBumpEnable]->GetIntValue() != 0 );
		bool hasBump = !g_pConfig->m_bFastNoBump && params[info.m_nBumpmap]->IsTexture() && bShouldUseBump;
#ifdef _MSC_VER
		bool hasSSBump = !pContextData->m_bFastnormalHack && hasBump && ( info.m_nSelfShadowedBumpFlag != -1 ) && ( params[info.m_nSelfShadowedBumpFlag]->GetIntValue() );
#else
		bool hasSSBump = hasBump && !pContextData->m_bFastnormalHack && ( info.m_nSelfShadowedBumpFlag != -1 ) && ( params[info.m_nSelfShadowedBumpFlag]->GetIntValue() );
#endif
		bool hasDetailTexture = !pContextData->m_bForceMinimal && !bSeamlessMapping && params[info.m_nDetail]->IsTexture() && ( nDetailBlendMode != DETAIL_BLEND_MODE_NONE );
		bool hasBump2 = params[info.m_nBasenormalmap2]->IsDefined() && hasBump && !pContextData->m_bForceSingleBump && !pContextData->m_bFastnormalHack;
		bool hasBump3 = params[info.m_nBasenormalmap3]->IsDefined() && hasBump && hasBump2;
		bool hasBump4 = params[info.m_nBasenormalmap4]->IsDefined() && hasBump && hasBump3;
		bool hasEnvmap = !pContextData->m_bForceMinimal && params[info.m_nEnvmap]->IsTexture() && !g_pConfig->bEditMode && !pShader->CanUseEditorMaterials();
		int bumpCount = 0;
		if ( hasBump && !pContextData->m_bFastnormalHack )
		{
			bumpCount = 1;
			if ( hasBump2 )
			{
				bumpCount = 2;
				if ( hasBump3 )
				{
					bumpCount = 3;
					if ( hasBump4 )
						bumpCount = 4;
				}
			}
		}

		pContextData->m_bFullyOpaque = true;
		pContextData->m_bFullyOpaqueWithoutAlphaTest = true;

		if ( pShaderShadow || bNeedRegenStaticCmds )
		{
			bool hasVertexColor = IS_FLAG_SET( MATERIAL_VAR_VERTEXCOLOR );

			if ( hasDetailTexture )
			{
				ITexture *pDetailTexture = params[info.m_nDetail]->GetTextureValue();
				if ( pDetailTexture->GetFlags() & TEXTUREFLAGS_SSBUMP )
				{
					if ( hasBump )
						nDetailBlendMode = 10;
					else
						nDetailBlendMode = 11;
				}
			}

			if ( pShaderShadow )
			{
				pShaderShadow->EnableTexture( SHADER_SAMPLER0, true );
				pShaderShadow->EnableSRGBRead( SHADER_SAMPLER0, true );
				pShaderShadow->EnableTexture( SHADER_SAMPLER1, true );
				pShaderShadow->EnableSRGBRead( SHADER_SAMPLER1, true );
				pShaderShadow->EnableTexture( SHADER_SAMPLER2, true );
				pShaderShadow->EnableSRGBRead( SHADER_SAMPLER2, true );
				pShaderShadow->EnableTexture( SHADER_SAMPLER3, true );
				pShaderShadow->EnableSRGBRead( SHADER_SAMPLER3, true );
				pShaderShadow->EnableTexture( SHADER_SAMPLER4, true );
				pShaderShadow->EnableTexture( SHADER_SAMPLER10, true );
				pShaderShadow->EnableTexture( SHADER_SAMPLER11, true );
				pShaderShadow->EnableTexture( SHADER_SAMPLER15, true );

				if ( !pContextData->m_bForceMinimal )
				{
					if ( hasBump )
						pShaderShadow->EnableTexture( SHADER_SAMPLER5, true );
					if ( bumpCount >= 2 )
					{
						pShaderShadow->EnableTexture( SHADER_SAMPLER6, true );
						if ( bumpCount >= 3 )
						{
							pShaderShadow->EnableTexture( SHADER_SAMPLER7, true );
							if ( bumpCount >= 4 )
								pShaderShadow->EnableTexture( SHADER_SAMPLER8, true );
						}
					}
					if ( hasEnvmap )
					{
						pShaderShadow->EnableTexture( SHADER_SAMPLER9, true );
						pShaderShadow->EnableSRGBRead( SHADER_SAMPLER9, g_pHardwareConfig->GetHDRType() == HDR_TYPE_NONE );
					}
					if ( hasDetailTexture )
					{
						pShaderShadow->EnableTexture( SHADER_SAMPLER12, true );
						pShaderShadow->EnableSRGBRead( SHADER_SAMPLER12, IsSRGBDetailTexture( nDetailBlendMode ) );
					}
					if ( bHasSpecMap )
					{
						pShaderShadow->EnableTexture( SHADER_SAMPLER13, true );
						pShaderShadow->EnableSRGBRead( SHADER_SAMPLER13, false );
					}
					if ( bHasMoss )
					{
						pShaderShadow->EnableTexture( SHADER_SAMPLER14, true );
						pShaderShadow->EnableSRGBRead( SHADER_SAMPLER14, true );
					}
				}
			}

			if ( bNeedRegenStaticCmds )
			{
				pContextData->ResetStaticCmds();
				CCommandBufferBuilder< CFixedCommandStorageBuffer< 5000 > > staticCmdsBuf;

				if( !hasBaseTexture )
				{
					if( hasEnvmap )
					{
						// if we only have an envmap (no basetexture), then we want the albedo to be black.
						staticCmdsBuf.BindStandardTexture( SHADER_SAMPLER0, TEXTURE_BLACK );
					}
					else
					{
						staticCmdsBuf.BindStandardTexture( SHADER_SAMPLER0, TEXTURE_WHITE );
					}
				}
#ifdef _MSC_VER
				if ( pContextData->m_bOnePixelTextures )
					staticCmdsBuf.BindStandardTexture( SHADER_SAMPLER4, TEXTURE_LIGHTMAP );
				else
					staticCmdsBuf.BindStandardTexture( SHADER_SAMPLER4, TEXTURE_LIGHTMAP );
#else
				staticCmdsBuf.BindStandardTexture( SHADER_SAMPLER4, TEXTURE_LIGHTMAP );
#endif

				if ( bSeamlessMapping )
				{
					staticCmdsBuf.SetVertexShaderConstant4(
						VERTEX_SHADER_SHADER_SPECIFIC_CONST_0,
						params[info.m_nSeamlessMappingScale]->GetFloatValue(),0,0,0 );
				}
				staticCmdsBuf.StoreEyePosInPixelShaderConstant( 15 );
				staticCmdsBuf.SetPixelShaderFogParams( 16 );
				staticCmdsBuf.End();
				// now, copy buf
				pContextData->m_pStaticCmds = new uint8[staticCmdsBuf.Size()];
				memcpy( pContextData->m_pStaticCmds, staticCmdsBuf.Base(), staticCmdsBuf.Size() );
			}

			if ( pShaderShadow )
			{
				pShader->DisableAlphaBlending();

#ifdef _MSC_VER
				unsigned int flags = VERTEX_POSITION | VERTEX_NORMAL | VERTEX_TANGENT_S | VERTEX_TANGENT_T;
				if ( hasVertexColor )
				{
					flags |= VERTEX_COLOR;
				}
				flags |= VERTEX_SPECULAR;

				// texcoord0 : base texcoord
				// texcoord1 : lightmap texcoord
				// texcoord2 : lightmap texcoord offset
				int numTexCoords = 2;
				if( hasBump )
				{
					numTexCoords = 3;
				}

				int nTexture3BlendMode = ( !pContextData->m_bTexturedPolys && info.m_nTexture3BlendMode != -1 && params[info.m_nTexture3BlendMode]->GetIntValue() != 0 ) ? 1 : 0;
				int nTexture4BlendMode = ( !pContextData->m_bTexturedPolys && info.m_nTexture4BlendMode != -1 && params[info.m_nTexture4BlendMode]->GetIntValue() != 0 ) ? 1 : 0;

				pShaderShadow->VertexShaderVertexFormat( flags, numTexCoords, 0, 0 );

#else
				unsigned int flags = VERTEX_POSITION | VERTEX_NORMAL | VERTEX_SPECULAR | VERTEX_TANGENT_S | VERTEX_TANGENT_T;
				if ( hasVertexColor )
				{
					flags |= VERTEX_COLOR;
				}

				// texcoord0 : base texcoord
				// texcoord1 : lightmap texcoord
				// texcoord2 : lightmap texcoord offset
				int numTexCoords = 2;
				if( hasBump )
				{
					numTexCoords = 3;
				}
				int nTexture3BlendMode = 0;
				int nTexture4BlendMode = 0;
				if ( !pContextData->m_bTexturedPolys )
				{
					if ( info.m_nTexture3BlendMode != -1 && params[info.m_nTexture3BlendMode]->GetIntValue() != 0 )
						nTexture3BlendMode = 1;
					if ( info.m_nTexture4BlendMode != -1 && params[info.m_nTexture4BlendMode]->GetIntValue() != 0 )
						nTexture4BlendMode = 1;
				}

				pShaderShadow->VertexShaderVertexFormat( flags, numTexCoords, 0, 0 );


#endif
				bool hasBaseAlphaEnvmapMask = !pContextData->m_bTexturedPolys && IS_FLAG_SET( MATERIAL_VAR_BASEALPHAENVMAPMASK );
				int bumpmap_variant = ( hasSSBump ) ? 2 : hasBump;

				DECLARE_STATIC_VERTEX_SHADER( gb4way_vs30 );
				SET_STATIC_VERTEX_SHADER_COMBO( BUMPMAP, hasBump );
				SET_STATIC_VERTEX_SHADER_COMBO( VERTEXCOLOR, IS_FLAG_SET( MATERIAL_VAR_VERTEXCOLOR ) );
				SET_STATIC_VERTEX_SHADER_COMBO( SEAMLESS, bSeamlessMapping );
				SET_STATIC_VERTEX_SHADER( gb4way_vs30 );

#ifdef OSX
				if ( MacMetalShaders() )
				{
					DECLARE_STATIC_PIXEL_SHADER( gb4way_ps30 );
					int nMossMode = GetIntParam( info.m_nMossEnable, params );
					int nSpecMode = GetIntParam( info.m_nSpecmapMode, params );
					SET_STATIC_PIXEL_SHADER_COMBO( MOSS, bHasMoss ? nMossMode : 0 );
					SET_STATIC_PIXEL_SHADER_COMBO( NEW_SPECMAP, bHasSpecMap ? nSpecMode : 0 );
					SET_STATIC_PIXEL_SHADER_COMBO( BUMPMAP, bumpmap_variant );
					SET_STATIC_PIXEL_SHADER_COMBO( BUMPMAP_COUNT, bumpCount );
					SET_STATIC_PIXEL_SHADER_COMBO( TEXTURE3_BLENDMODE, nTexture3BlendMode );
					SET_STATIC_PIXEL_SHADER_COMBO( TEXTURE4_BLENDMODE, nTexture4BlendMode );
					SET_STATIC_PIXEL_SHADER_COMBO( CUBEMAP, hasEnvmap );
					SET_STATIC_PIXEL_SHADER_COMBO( BASEALPHAENVMAPMASK, hasBaseAlphaEnvmapMask );
					SET_STATIC_PIXEL_SHADER_COMBO( SEAMLESS, bSeamlessMapping );
					SET_STATIC_PIXEL_SHADER_COMBO( DETAIL_BLEND_MODE, nDetailBlendMode );
					SET_STATIC_PIXEL_SHADER_COMBO( USE_FAST_NORMALS, hasBump && pContextData->m_bFastnormalHack );
					SET_STATIC_PIXEL_SHADER_COMBO( SHADER_SPECIAL_MODE, pContextData->m_bTexturedPolys );
					SET_STATIC_PIXEL_SHADER( gb4way_ps30 );
				}
				else
				{
					DECLARE_STATIC_PIXEL_SHADER( gb4way_ps30_togl );
					SET_STATIC_PIXEL_SHADER_COMBO( BUMPMAP, bumpmap_variant );
					SET_STATIC_PIXEL_SHADER_COMBO( BUMPMAP_COUNT, bumpCount );
					SET_STATIC_PIXEL_SHADER_COMBO( TEXTURE3_BLENDMODE, nTexture3BlendMode );
					SET_STATIC_PIXEL_SHADER_COMBO( TEXTURE4_BLENDMODE, nTexture4BlendMode );
					SET_STATIC_PIXEL_SHADER_COMBO( CUBEMAP, hasEnvmap );
					SET_STATIC_PIXEL_SHADER_COMBO( BASEALPHAENVMAPMASK, hasBaseAlphaEnvmapMask );
					SET_STATIC_PIXEL_SHADER_COMBO( SEAMLESS, bSeamlessMapping );
					SET_STATIC_PIXEL_SHADER_COMBO( DETAIL_BLEND_MODE, nDetailBlendMode );
					SET_STATIC_PIXEL_SHADER_COMBO( USE_FAST_NORMALS, hasBump && pContextData->m_bFastnormalHack );
					SET_STATIC_PIXEL_SHADER_COMBO( SHADER_SPECIAL_MODE, pContextData->m_bTexturedPolys );
					int psh_forgot_to_set_static_MOSS = 0;
					int psh_forgot_to_set_static_NEW_SPECMAP = 0;
					SET_STATIC_PIXEL_SHADER( gb4way_ps30_togl );
				}
#else
#line 567
#if defined( DX_TO_GL_ABSTRACTION )
				DECLARE_STATIC_PIXEL_SHADER( gb4way_ps30_togl );
#ifdef _MSC_VER
				NOTE_UNUSED( nMossMode );
				NOTE_UNUSED( nSpecMode );
#endif
#else
				DECLARE_STATIC_PIXEL_SHADER( gb4way_ps30 );
#ifndef _MSC_VER
				int nMossMode = GetIntParam( info.m_nMossEnable, params );
				int nSpecMode = GetIntParam( info.m_nSpecmapMode, params );
#endif
				SET_STATIC_PIXEL_SHADER_COMBO( MOSS, bHasMoss ? nMossMode : 0 );
				SET_STATIC_PIXEL_SHADER_COMBO( NEW_SPECMAP, bHasSpecMap ? nSpecMode : 0 );
#endif
				SET_STATIC_PIXEL_SHADER_COMBO( BUMPMAP, bumpmap_variant );
				SET_STATIC_PIXEL_SHADER_COMBO( BUMPMAP_COUNT, bumpCount );
				SET_STATIC_PIXEL_SHADER_COMBO( TEXTURE3_BLENDMODE, nTexture3BlendMode );
				SET_STATIC_PIXEL_SHADER_COMBO( TEXTURE4_BLENDMODE, nTexture4BlendMode );
				SET_STATIC_PIXEL_SHADER_COMBO( CUBEMAP, hasEnvmap );
				SET_STATIC_PIXEL_SHADER_COMBO( BASEALPHAENVMAPMASK, hasBaseAlphaEnvmapMask );
				SET_STATIC_PIXEL_SHADER_COMBO( SEAMLESS, bSeamlessMapping );
				SET_STATIC_PIXEL_SHADER_COMBO( DETAIL_BLEND_MODE, nDetailBlendMode );
				SET_STATIC_PIXEL_SHADER_COMBO( USE_FAST_NORMALS, hasBump && pContextData->m_bFastnormalHack );
				SET_STATIC_PIXEL_SHADER_COMBO( SHADER_SPECIAL_MODE, pContextData->m_bTexturedPolys );
#if defined( DX_TO_GL_ABSTRACTION )
				int psh_forgot_to_set_static_MOSS = 0;
				int psh_forgot_to_set_static_NEW_SPECMAP = 0;
				SET_STATIC_PIXEL_SHADER( gb4way_ps30_togl );
#else
				SET_STATIC_PIXEL_SHADER( gb4way_ps30 );
#endif
#endif
#line 599

				pShaderShadow->EnableAlphaWrites( true );
				pShaderShadow->EnableSRGBWrite( true );

				pShader->DefaultFog();
			}
		}

		if ( pShaderAPI && ( pContextData->m_bMaterialVarsChanged ) )
		{
			// need to regenerate the semistatic cmds
			pContextData->m_SemiStaticCmdsOut.Reset();
			pContextData->m_bMaterialVarsChanged = false;
			pContextData->m_bVertexShaderFastPath = true;

			pContextData->m_SemiStaticCmdsOut.SetEnvMapTintPixelShaderDynamicState( 0, info.m_nEnvmapTint );

			float vBlendParams[60];
			memset( vBlendParams, 0, sizeof( vBlendParams ) );
			if ( info.m_nTexture2uvScale != -1 )
			{
				params[ info.m_nTexture2uvScale ]->GetVecValue( &vBlendParams[ 0 ], 2 );
			}
			if ( info.m_nTexture3uvScale != -1 )
			{
				params[ info.m_nTexture3uvScale ]->GetVecValue( &vBlendParams[ 2 ], 2 );
			}
			vBlendParams[ 4 ] = clamp( GetFloatParam( info.m_nTexture4BlendStart, params, 0.0f ), 0.0f, 1.0f );
			vBlendParams[ 5 ] = clamp( GetFloatParam( info.m_nTexture4BlendEnd, params, 1.0f ), 0.0f, 1.0f );
			if ( info.m_nTexture4uvScale != -1 )
			{
				params[ info.m_nTexture4uvScale ]->GetVecValue( &vBlendParams[ 6 ], 2 );
			}
			else
			{
				vBlendParams[ 6 ] = 1.0f;
				vBlendParams[ 7 ] = 1.0f;
			}

			vBlendParams[ 8 ] = clamp( GetFloatParam( info.m_nTexture1LumStart, params, 0.0f ), 0.0f, 1.0f );
			vBlendParams[ 9 ] = clamp( GetFloatParam( info.m_nTexture1LumEnd, params, 1.0f ), 0.0f, 1.0f );
			vBlendParams[ 10 ] = clamp( GetFloatParam( info.m_nTexture2LumStart, params, 0.0f ), 0.0f, 1.0f );
			vBlendParams[ 11 ] = clamp( GetFloatParam( info.m_nTexture2LumEnd, params, 1.0f ), 0.0f, 1.0f );
			vBlendParams[ 12 ] = clamp( GetFloatParam( info.m_nTexture3LumStart, params, 0.0f ), 0.0f, 1.0f );
			vBlendParams[ 13 ] = clamp( GetFloatParam( info.m_nTexture3LumEnd, params, 1.0f ), 0.0f, 1.0f );
			vBlendParams[ 14 ] = clamp( GetFloatParam( info.m_nTexture4LumStart, params, 0.0f ), 0.0f, 1.0f );
			vBlendParams[ 15 ] = clamp( GetFloatParam( info.m_nTexture4LumEnd, params, 1.0f ), 0.0f, 1.0f );

			vBlendParams[ 16 ] = clamp( GetFloatParam( info.m_nLumBlendFactor2, params, 1.0f ), 0.0f, 1.0f );
			vBlendParams[ 17 ] = clamp( GetFloatParam( info.m_nLumBlendFactor3, params, 1.0f ), 0.0f, 1.0f );
			vBlendParams[ 18 ] = clamp( GetFloatParam( info.m_nLumBlendFactor4, params, 1.0f ), 0.0f, 1.0f );

			vBlendParams[ 20 ] = clamp( GetFloatParam( info.m_nTexture2BlendStart, params, 0.0f ), 0.0f, 1.0f );
			vBlendParams[ 21 ] = clamp( GetFloatParam( info.m_nTexture2BlendEnd, params, 1.0f ), 0.0f, 1.0f );
			vBlendParams[ 22 ] = clamp( GetFloatParam( info.m_nTexture3BlendStart, params, 0.0f ), 0.0f, 1.0f );
			vBlendParams[ 23 ] = clamp( GetFloatParam( info.m_nTexture3BlendEnd, params, 1.0f ), 0.0f, 1.0f );

			if ( g_pConfig->bShowSpecular && my_mat_fullbright.GetInt() != 2 )
			{
				params[ info.m_nEnvmapTint ]->GetVecValue( &vBlendParams[ 24 ], 4 );
			}

			if ( hasDetailTexture )
			{
				vBlendParams[ 25 ] = 1.0f;
				vBlendParams[ 26 ] = 1.0f;
				vBlendParams[ 27 ] = 1.0f;
				vBlendParams[ 28 ] = 1.0f;
				if ( info.m_nDetailTint != -1 )
				{
					params[ info.m_nDetailTint ]->GetVecValue( &vBlendParams[ 25 ], 3 );
				}
				vBlendParams[ 29 ] = clamp( GetFloatParam( info.m_nDetailTextureBlendFactor, params, 1.0f ), 0.0f, 1.0f );
				vBlendParams[ 30 ] = clamp( GetFloatParam( info.m_nDetailTextureBlendFactor2, params, 1.0f ), 0.0f, 1.0f );
				vBlendParams[ 31 ] = clamp( GetFloatParam( info.m_nDetailTextureBlendFactor3, params, 1.0f ), 0.0f, 1.0f );
				vBlendParams[ 32 ] = clamp( GetFloatParam( info.m_nDetailTextureBlendFactor4, params, 1.0f ), 0.0f, 1.0f );
			}

			float envmapContrast = params[info.m_nEnvmapContrast]->GetFloatValue();
			float envmapSaturation = params[info.m_nEnvmapSaturation]->GetFloatValue();
			float fresnelReflection = params[info.m_nFresnelReflection]->GetFloatValue();

			pContextData->m_bPixelShaderFastPath = true;
			bool bUsingContrastOrSaturation = hasEnvmap && ( ( (envmapContrast != 0.0f) && (envmapContrast != 1.0f) ) || (envmapSaturation != 1.0f) );
			bool bUsingFresnel = hasEnvmap && (fresnelReflection != 1.0f);
			if ( bUsingContrastOrSaturation || bUsingFresnel || !g_pConfig->bShowSpecular )
			{
				pContextData->m_bPixelShaderFastPath = false;
#ifdef _MSC_VER
			}
			if ( !pContextData->m_bPixelShaderFastPath )
			{
#else
#endif
				params[ info.m_nEnvmapContrast ]->GetVecValue( &vBlendParams[ 33 ], 4 );
				params[ info.m_nEnvmapSaturation ]->GetVecValue( &vBlendParams[ 37 ], 4 );
				float flFresnel = params[info.m_nFresnelReflection]->GetFloatValue();
				// [ 0, 0, 1-R(0), R(0) ]
				vBlendParams[ 41 ] = 0.0f;
				vBlendParams[ 42 ] = 0.0f;
				vBlendParams[ 43 ] = 1.0f - flFresnel;
				vBlendParams[ 44 ] = flFresnel;
			}

			// texture binds
			if ( hasBaseTexture )
			{
				if ( pContextData->m_bOnePixelTextures )
				{
					pContextData->m_SemiStaticCmdsOut.BindStandardTexture( SHADER_SAMPLER0, TEXTURE_WHITE );
					pContextData->m_SemiStaticCmdsOut.BindStandardTexture( SHADER_SAMPLER1, TEXTURE_WHITE );
					pContextData->m_SemiStaticCmdsOut.BindStandardTexture( SHADER_SAMPLER2, TEXTURE_WHITE );
					pContextData->m_SemiStaticCmdsOut.BindStandardTexture( SHADER_SAMPLER3, TEXTURE_WHITE );
				}
				else
				{
					pContextData->m_SemiStaticCmdsOut.BindTexture( pShader, SHADER_SAMPLER0, info.m_nBaseTexture, info.m_nBaseTextureFrame );
					pContextData->m_SemiStaticCmdsOut.BindTexture( pShader, SHADER_SAMPLER1, info.m_nBaseTexture2, info.m_nBaseTexture2Frame );
					pContextData->m_SemiStaticCmdsOut.BindTexture( pShader, SHADER_SAMPLER2, info.m_nBaseTexture3, info.m_nBaseTexture3Frame );
					pContextData->m_SemiStaticCmdsOut.BindTexture( pShader, SHADER_SAMPLER3, info.m_nBaseTexture4, info.m_nBaseTexture4Frame );
				}
			}

			if ( hasDetailTexture )
			{
				if ( pContextData->m_bOnePixelTextures )
					pContextData->m_SemiStaticCmdsOut.BindStandardTexture( SHADER_SAMPLER12, TEXTURE_WHITE );
				else
					pContextData->m_SemiStaticCmdsOut.BindTexture( pShader, SHADER_SAMPLER12, info.m_nDetail, info.m_nDetailFrame );
			}

			if ( !pContextData->m_bFastnormalHack && hasBump )
			{
				if ( !g_pConfig->m_bFastNoBump && !pContextData->m_bOnePixelTextures )
				{
					pContextData->m_SemiStaticCmdsOut.BindTexture( pShader, SHADER_SAMPLER5, info.m_nBumpmap, info.m_nBumpFrame );
					if ( hasBump2 )
						pContextData->m_SemiStaticCmdsOut.BindTexture( pShader, SHADER_SAMPLER6, info.m_nBasenormalmap2, info.m_nBasenormalmap2frame );
					if ( hasBump3 )
						pContextData->m_SemiStaticCmdsOut.BindTexture( pShader, SHADER_SAMPLER7, info.m_nBasenormalmap3, info.m_nBasenormalmap3frame );
					if ( hasBump4 )
						pContextData->m_SemiStaticCmdsOut.BindTexture( pShader, SHADER_SAMPLER8, info.m_nBasenormalmap4, info.m_nBasenormalmap4frame );
				}
				else
				{
					pContextData->m_SemiStaticCmdsOut.BindStandardTexture( SHADER_SAMPLER5, TEXTURE_NORMALMAP_FLAT );
					if ( hasBump2 )
						pContextData->m_SemiStaticCmdsOut.BindStandardTexture( SHADER_SAMPLER6, TEXTURE_NORMALMAP_FLAT );
					if ( hasBump3 )
						pContextData->m_SemiStaticCmdsOut.BindStandardTexture( SHADER_SAMPLER7, TEXTURE_NORMALMAP_FLAT );
					if ( hasBump4 )
						pContextData->m_SemiStaticCmdsOut.BindStandardTexture( SHADER_SAMPLER8, TEXTURE_NORMALMAP_FLAT );
				}
			}

			float color[4] = { 1.0f, 1.0f, 1.0f, 1.0f };
			pShader->ComputeModulationColor( color );
			float flLScale = pShaderAPI->GetLightMapScaleFactor();
			color[0] *= flLScale;
			color[1] *= flLScale;
			color[2] *= flLScale;
			pContextData->m_SemiStaticCmdsOut.SetVertexShaderConstant( VERTEX_SHADER_MODULATION_COLOR, color );
			pContextData->m_SemiStaticCmdsOut.SetPixelShaderConstant( 17, color );

			if ( bHasSpecMap )
			{
				if ( pContextData->m_bOnePixelTextures )
					pContextData->m_SemiStaticCmdsOut.BindStandardTexture( SHADER_SAMPLER13, TEXTURE_WHITE );
				else
					pContextData->m_SemiStaticCmdsOut.BindTexture( pShader, SHADER_SAMPLER13, info.m_nSpecmapTexture, -1 );
			}

			if ( bHasMoss )
			{
				if ( pContextData->m_bOnePixelTextures )
					pContextData->m_SemiStaticCmdsOut.BindStandardTexture( SHADER_SAMPLER14, TEXTURE_WHITE );
				else
					pContextData->m_SemiStaticCmdsOut.BindTexture( pShader, SHADER_SAMPLER14, info.m_nMossTexture, -1 );

				params[ info.m_nMossRefDirection ]->GetVecValue( &vBlendParams[ 45 ], 3 );
				float flSeamlessScale = params[ info.m_nSeamlessMappingScale ]->GetFloatValue();
#ifdef _MSC_VER
				vBlendParams[ 48 ] = GetFloatParam( info.m_nMossScale, params, 1.0f ) / ( ( flSeamlessScale > 0.0f && params[ info.m_nMossScaleTurnOnAbsolute ]->GetIntValue() ) ? 1.0f : flSeamlessScale );
#else
				float flMossScale = GetFloatParam( info.m_nMossScale, params, 1.0f );
				if ( flSeamlessScale > 0.0f && params[ info.m_nMossScaleTurnOnAbsolute ]->GetIntValue() )
				{
					flSeamlessScale = 1.0f;
				}
				vBlendParams[ 48 ] = flMossScale / flSeamlessScale;
#endif
#ifdef _MSC_VER
				vBlendParams[ 49 ] = cosf( DEG2RAD( GetFloatParam( info.m_nMossAngleTheta, params, 0.0f ) * 0.5f ) );
				vBlendParams[ 50 ] = cosf( DEG2RAD( GetFloatParam( info.m_nMossAnglePhi, params, 0.0f ) * 0.5f ) );
#else
				vBlendParams[ 49 ] = ( info.m_nMossAngleTheta != -1 ) ? cosf( DEG2RAD( params[ info.m_nMossAngleTheta ]->GetFloatValue() * 0.5f ) ) : 1.0f;
				vBlendParams[ 50 ] = ( info.m_nMossAnglePhi != -1 ) ? cosf( DEG2RAD( params[ info.m_nMossAnglePhi ]->GetFloatValue() * 0.5f ) ) : 1.0f;
#endif
				vBlendParams[ 51 ] = GetFloatParam( info.m_nMossAngleFalloff, params, 0.0f );
				vBlendParams[ 52 ] = GetFloatParam( info.m_nMossBlendFactor, params, 0.0f );
			}

			if ( !pContextData->m_bForceMinimal )
			{
				if ( info.m_nSpecularcolor != -1 )
				{
					params[ info.m_nSpecularcolor ]->GetVecValue( &vBlendParams[ 53 ], 3 );
				}
				if ( info.m_nSpeculargloss != -1 )
				{
					vBlendParams[ 56 ] = params[ info.m_nSpeculargloss ]->GetFloatValue();
				}
			}
			pContextData->m_SemiStaticCmdsOut.SetPixelShaderConstant( 0, vBlendParams, 15 );

			pContextData->m_SemiStaticCmdsOut.End();
		}
	}
	DYNAMIC_STATE
	{
		CCommandBufferBuilder< CFixedCommandStorageBuffer< 1000 > > DynamicCmdsOut;
		DynamicCmdsOut.Call( pContextData->m_pStaticCmds );
		DynamicCmdsOut.Call( pContextData->m_SemiStaticCmdsOut.Base() );

		if ( !pContextData->m_bForceMinimal && params[info.m_nEnvmap]->IsTexture() )
		{
			DynamicCmdsOut.BindTexture( pShader, SHADER_SAMPLER9, info.m_nEnvmap, info.m_nEnvmapFrame );
		}

		MaterialFogMode_t fogType = pShaderAPI->GetSceneFogMode();

		DECLARE_DYNAMIC_VERTEX_SHADER( gb4way_vs30 );
		SET_DYNAMIC_VERTEX_SHADER_CMD( DynamicCmdsOut, gb4way_vs30 );

		bool bPixelShaderFastPath = false;
		if ( pContextData->m_bPixelShaderFastPath )
			bPixelShaderFastPath = true;
		bool bFastPath = false;
		if ( bPixelShaderFastPath )
			bFastPath = true;

#ifdef _MSC_VER
		bool bWriteDepthToAlpha;
		bool bWriteWaterFogToAlpha;
		if ( pContextData->m_bFullyOpaque && !pContextData->m_bTexturedPolys )
		{
			bWriteDepthToAlpha = pShaderAPI->ShouldWriteDepthToDestAlpha();
			bWriteWaterFogToAlpha = (fogType == MATERIAL_FOG_LINEAR_BELOW_FOG_Z);
		}
		else
		{
			bWriteDepthToAlpha = false;
			bWriteWaterFogToAlpha = false;
		}

		float envmapContrast = params[info.m_nEnvmapContrast]->GetFloatValue();

		int nLightBufferQuality = ( !pContextData->m_bForceMinimal && nGBufferMode != 2 ) ? pShaderAPI->GetGLightBuffer_qualityLevel() : 0;

		bool bCSMEnabled;
		if ( !pContextData->m_bTexturedPolys && nGBufferMode != 2 &&
			 g_pHardwareConfig->SupportsCascadedShadowMapping() && pShaderAPI->IsCascadedShadowMapping() )
		{
			bCSMEnabled = true;
			ITexture *pDepthTextureAtlas = NULL;
			const CascadedShadowMappingState_t &cascadeState = pShaderAPI->GetCascadedShadowMappingState( &pDepthTextureAtlas, true );
			if ( pDepthTextureAtlas )
			{
				DynamicCmdsOut.BindTexture( pShader, SHADER_SAMPLER15, pDepthTextureAtlas, 0 );
				DynamicCmdsOut.SetPixelShaderConstant( 64, cascadeState.m_vLightColor.Base(), 1 );
			}
			else
			{
				bCSMEnabled = false;
			}
		}
		else
		{
			bCSMEnabled = false;
		}

		if ( IsTextureSet( info.m_nEnvmap, params ) )
#else
		bool bWriteDepthToAlpha = false;
		bool bWriteWaterFogToAlpha = false;
		if ( pContextData->m_bFullyOpaque && !pContextData->m_bTexturedPolys )
		{
			bWriteDepthToAlpha = pShaderAPI->ShouldWriteDepthToDestAlpha();
			bWriteWaterFogToAlpha = (fogType == MATERIAL_FOG_LINEAR_BELOW_FOG_Z);
		}

		float envmapContrast = params[info.m_nEnvmapContrast]->GetFloatValue();

		int nLightBufferQuality = 0;
		if ( !pContextData->m_bForceMinimal && nGBufferMode != 2 )
		{
			nLightBufferQuality = pShaderAPI->GetGLightBuffer_qualityLevel();
		}

		bool bCSMEnabled = false;
		if ( !pContextData->m_bTexturedPolys )
		if ( nGBufferMode != 2 &&
			 g_pHardwareConfig->SupportsCascadedShadowMapping() && pShaderAPI->IsCascadedShadowMapping() )
		{
			ITexture *pDepthTextureAtlas = NULL;
			const CascadedShadowMappingState_t &cascadeState = pShaderAPI->GetCascadedShadowMappingState( &pDepthTextureAtlas, true );
			if ( pDepthTextureAtlas )
			{
				DynamicCmdsOut.BindTexture( pShader, SHADER_SAMPLER15, pDepthTextureAtlas, 0 );
				DynamicCmdsOut.SetPixelShaderConstant( 64, cascadeState.m_vLightColor.Base(), 1 );
				bCSMEnabled = true;
			}
		}

		if ( ( info.m_nEnvmap != -1 ) && params[info.m_nEnvmap]->IsTexture() )
#endif
		{
			Vector4D vOrigin, vBoxMin, vBoxMax;
			if ( !params[info.m_nEnvmap]->GetLocalParallaxCubemapVolume( vOrigin.AsVector3D(), vBoxMin.AsVector3D(), vBoxMax.AsVector3D() ) )
			{
				if ( ( info.m_nEnvmapparallaxorigin >= 0 ) && params[info.m_nEnvmapparallaxorigin]->IsDefined() )
					params[info.m_nEnvmapparallaxorigin]->GetVecValue( vOrigin.Base(), 3 );
				if ( ( info.m_nEnvmapparallaxboxmin >= 0 ) && params[info.m_nEnvmapparallaxboxmin]->IsDefined() )
					params[info.m_nEnvmapparallaxboxmin]->GetVecValue( vBoxMin.Base(), 3 );
				if ( ( info.m_nEnvmapparallaxboxmax >= 0 ) && params[info.m_nEnvmapparallaxboxmax]->IsDefined() )
					params[info.m_nEnvmapparallaxboxmax]->GetVecValue( vBoxMax.Base(), 3 );
			}
			DynamicCmdsOut.SetPixelShaderConstant( 48, vOrigin.Base(), 1 );
			DynamicCmdsOut.SetPixelShaderConstant( 49, vBoxMin.Base(), 1 );
			DynamicCmdsOut.SetPixelShaderConstant( 50, vBoxMax.Base(), 1 );
		}

#if defined( DX_TO_GL_ABSTRACTION )
		DECLARE_DYNAMIC_PIXEL_SHADER( gb4way_ps30_togl );
#else
		DECLARE_DYNAMIC_PIXEL_SHADER( gb4way_ps30 );
#endif
		SET_DYNAMIC_PIXEL_SHADER_COMBO( LIGHTBUFFER_QUALITY, nLightBufferQuality );
		SET_DYNAMIC_PIXEL_SHADER_COMBO( FASTPATH, !pContextData->m_bTexturedPolys && bFastPath );
		SET_DYNAMIC_PIXEL_SHADER_COMBO( FASTPATHENVMAPCONTRAST, !pContextData->m_bTexturedPolys && ( bPixelShaderFastPath && envmapContrast == 1.0f ) );
		SET_DYNAMIC_PIXEL_SHADER_COMBO( WRITE_DEPTH_TO_DESTALPHA, bWriteDepthToAlpha );
		SET_DYNAMIC_PIXEL_SHADER_COMBO( WRITEWATERFOGTODESTALPHA, bWriteWaterFogToAlpha );
		SET_DYNAMIC_PIXEL_SHADER_COMBO( CASCADED_SHADOW_MAPPING, bCSMEnabled );
		SET_DYNAMIC_PIXEL_SHADER_COMBO( PIXELFOGTYPE, !pContextData->m_bTexturedPolys && pShaderAPI->GetPixelFogCombo() );
#if defined( DX_TO_GL_ABSTRACTION )
		SET_DYNAMIC_PIXEL_SHADER_CMD( DynamicCmdsOut, gb4way_ps30_togl );
#else
		SET_DYNAMIC_PIXEL_SHADER_CMD( DynamicCmdsOut, gb4way_ps30 );
#endif

		if ( pContextData->m_bFastnormalHack )
		{
			if ( nGBufferMode == 0 && pShaderAPI->GetGBufferTexNormal() )
				DynamicCmdsOut.BindTexture( pShader, SHADER_SAMPLER5, pShaderAPI->GetGBufferTexNormal(), 0 );
			else
				DynamicCmdsOut.BindStandardTexture( SHADER_SAMPLER5, TEXTURE_WHITE );
		}

		static ConVarRef r_nr_deferred_AA_fix_multiplier( "r_nr_deferred_AA_fix_multiplier" );
#if defined( DX_TO_GL_ABSTRACTION )
		if ( nGBufferMode == 0 )
		{
			ShaderViewport_t viewport;
			pShaderAPI->GetViewports( &viewport, 1 );
			Vector4D vScreenParams;
			vScreenParams.x = 1.0f / viewport.m_nWidth;
			vScreenParams.y = 1.0f / viewport.m_nHeight;
			vScreenParams.z = ( r_nr_deferred_AA_fix_multiplier.GetFloat() * 0.5f ) * vScreenParams.x;
			vScreenParams.w = ( r_nr_deferred_AA_fix_multiplier.GetFloat() * 0.5f ) * vScreenParams.y;
			DynamicCmdsOut.SetPixelShaderConstant( 18, vScreenParams.Base(), 1 );
			DynamicCmdsOut.BindTexture( pShader, SHADER_SAMPLER10, pShaderAPI->GetGBufferTexLightDiff(), 0 );
			if ( nLightBufferQuality )
			{
				DynamicCmdsOut.BindTexture( pShader, SHADER_SAMPLER11, pShaderAPI->GetGBufferTexLightSpec(), 0 );
			}
		}
		else if ( nGBufferMode != 1 )
		{
			ShaderViewport_t viewport;
			pShaderAPI->GetViewports( &viewport, 1 );
			Vector4D vScreenParams;
			vScreenParams.x = 1.0f / viewport.m_nWidth;
			vScreenParams.y = 1.0f / viewport.m_nHeight;
			vScreenParams.z = ( r_nr_deferred_AA_fix_multiplier.GetFloat() * 0.5f ) * vScreenParams.x;
			vScreenParams.w = ( r_nr_deferred_AA_fix_multiplier.GetFloat() * 0.5f ) * vScreenParams.y;
			DynamicCmdsOut.SetPixelShaderConstant( 6, vScreenParams.Base(), 1 );
			DynamicCmdsOut.BindStandardTexture( SHADER_SAMPLER10, TEXTURE_BLACK );
		}
#else
		switch ( nGBufferMode )
		{
		case 0:
		{
			ShaderViewport_t viewport;
			pShaderAPI->GetViewports( &viewport, 1 );
			Vector4D vScreenParams;
			vScreenParams.x = 1.0f / viewport.m_nWidth;
			vScreenParams.y = 1.0f / viewport.m_nHeight;
			vScreenParams.z = r_nr_deferred_AA_fix_multiplier.GetFloat() * 0.5f * vScreenParams.x;
			vScreenParams.w = r_nr_deferred_AA_fix_multiplier.GetFloat() * 0.5f * vScreenParams.y;
			DynamicCmdsOut.SetPixelShaderConstant( 18, vScreenParams.Base(), 1 );
			DynamicCmdsOut.BindTexture( pShader, SHADER_SAMPLER10, pShaderAPI->GetGBufferTexLightDiff(), 0 );
			if ( nLightBufferQuality )
			{
				DynamicCmdsOut.BindTexture( pShader, SHADER_SAMPLER11, pShaderAPI->GetGBufferTexLightSpec(), 0 );
			}
			break;
		}
		case 1:
			break;
		default:
		{
			ShaderViewport_t viewport;
			pShaderAPI->GetViewports( &viewport, 1 );
			Vector4D vScreenParams;
			vScreenParams.x = 1.0f / viewport.m_nWidth;
			vScreenParams.y = 1.0f / viewport.m_nHeight;
			vScreenParams.z = r_nr_deferred_AA_fix_multiplier.GetFloat() * 0.5f * vScreenParams.x;
			vScreenParams.w = r_nr_deferred_AA_fix_multiplier.GetFloat() * 0.5f * vScreenParams.y;
			DynamicCmdsOut.SetPixelShaderConstant( 6, vScreenParams.Base(), 1 );
			DynamicCmdsOut.BindStandardTexture( SHADER_SAMPLER10, TEXTURE_BLACK );
			break;
		}
		}
#endif

		DynamicCmdsOut.End();
		pShaderAPI->ExecuteCommandBuffer( DynamicCmdsOut.Base() );
	}
	pShader->Draw();
}
