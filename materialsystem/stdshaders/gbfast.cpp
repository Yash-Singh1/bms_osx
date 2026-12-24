//========= Copyright Valve Corporation, All rights reserved. ============//
//
// Purpose: Crowbar G-buffer pass for depth and normals only
//
//=============================================================================//

#include "BaseVSShader.h"

#include "GBFast_ps30.inc"
#include "GBFast_vs30.inc"

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

BEGIN_VS_SHADER_FLAGS( GBFast, "Help for GBFast", SHADER_NOT_EDITABLE )

	BEGIN_SHADER_PARAMS
		SHADER_PARAM( ALPHATESTREFERENCE, SHADER_PARAM_TYPE_FLOAT, "", "Alpha reference value" )
		SHADER_PARAM( GBUFFER_MODE, SHADER_PARAM_TYPE_INTEGER, "0", "0: gbuffer with normals 1: NormalMaps " )
		SHADER_PARAM( PROP_MODE, SHADER_PARAM_TYPE_INTEGER, "0", " 0: Brush 1: Prop" )
		SHADER_PARAM( BUMPMAP, SHADER_PARAM_TYPE_TEXTURE, "", "normal map" )
		SHADER_PARAM( TREESWAY, SHADER_PARAM_TYPE_INTEGER, "0", "" )
		SHADER_PARAM( TREESWAYHEIGHT, SHADER_PARAM_TYPE_FLOAT, "1000", "" )
		SHADER_PARAM( TREESWAYSTARTHEIGHT, SHADER_PARAM_TYPE_FLOAT, "0.2", "" )
		SHADER_PARAM( TREESWAYRADIUS, SHADER_PARAM_TYPE_FLOAT, "300", "" )
		SHADER_PARAM( TREESWAYSTARTRADIUS, SHADER_PARAM_TYPE_FLOAT, "0.1", "" )
		SHADER_PARAM( TREESWAYSPEED, SHADER_PARAM_TYPE_FLOAT, "1", "" )
		SHADER_PARAM( TREESWAYSPEEDHIGHWINDMULTIPLIER, SHADER_PARAM_TYPE_FLOAT, "2", "" )
		SHADER_PARAM( TREESWAYSTRENGTH, SHADER_PARAM_TYPE_FLOAT, "10", "" )
		SHADER_PARAM( TREESWAYSCRUMBLESPEED, SHADER_PARAM_TYPE_FLOAT, "0.1", "" )
		SHADER_PARAM( TREESWAYSCRUMBLESTRENGTH, SHADER_PARAM_TYPE_FLOAT, "0.1", "" )
		SHADER_PARAM( TREESWAYSCRUMBLEFREQUENCY, SHADER_PARAM_TYPE_FLOAT, "0.1", "" )
		SHADER_PARAM( TREESWAYFALLOFFEXP, SHADER_PARAM_TYPE_FLOAT, "1.5", "" )
		SHADER_PARAM( TREESWAYSCRUMBLEFALLOFFEXP, SHADER_PARAM_TYPE_FLOAT, "1.0", "" )
		SHADER_PARAM( TREESWAYSPEEDLERPSTART, SHADER_PARAM_TYPE_FLOAT, "3", "" )
		SHADER_PARAM( TREESWAYSPEEDLERPEND, SHADER_PARAM_TYPE_FLOAT, "6", "" )
	END_SHADER_PARAMS

	SHADER_INIT_PARAMS()
	{
		SET_FLAGS2( MATERIAL_VAR2_SUPPORTS_HW_SKINNING );
	}

	SHADER_FALLBACK
	{
		return 0;
	}

	SHADER_INIT
	{
	}

	SHADER_DRAW
	{
		bool bAlphaClip = IS_FLAG_SET( MATERIAL_VAR_ALPHATEST );
		int nTreeSwayMode = 0;
		nTreeSwayMode = clamp( GetIntParam( TREESWAY, params, 0 ), 0, 2 );
		bool bPropMode = GetIntParam( PROP_MODE, params, 0 ) > 0;
		int nGBufferMode = GetIntParam( GBUFFER_MODE, params, 0 );
		bool bGBufferMode = nGBufferMode > 0;

		SHADOW_STATE
		{
			unsigned int flags = VERTEX_POSITION | VERTEX_NORMAL;
			if ( bPropMode )
			{
				SET_FLAGS2( MATERIAL_VAR2_USES_VERTEXID );
				flags |= VERTEX_FORMAT_COMPRESSED;
			}
			pShaderShadow->VertexShaderVertexFormat( flags, 1, NULL, 0 );

			pShaderShadow->EnableColorWrites( true );
			pShaderShadow->EnableAlphaWrites( false );
			pShaderShadow->EnableSRGBWrite( false );
			pShaderShadow->EnableCulling( !IS_FLAG_SET( MATERIAL_VAR_NOCULL ) );

			DECLARE_STATIC_VERTEX_SHADER( gbfast_vs30 );
			SET_STATIC_VERTEX_SHADER_COMBO( GBUFFER_MODE, nGBufferMode );
			SET_STATIC_VERTEX_SHADER_COMBO( PROP_MODE, ( int ) ( bPropMode ) );
			SET_STATIC_VERTEX_SHADER_COMBO( TREESWAY, nTreeSwayMode );
			SET_STATIC_VERTEX_SHADER( gbfast_vs30 );

			if ( bAlphaClip || g_pHardwareConfig->PlatformRequiresNonNullPixelShaders() || bGBufferMode )
			{
				if ( bAlphaClip )
				{
					pShaderShadow->EnableTexture( SHADER_SAMPLER0, true );
					pShaderShadow->EnableSRGBRead( SHADER_SAMPLER0, true );
				}
				pShaderShadow->EnableTexture( SHADER_SAMPLER1, true );
				pShaderShadow->EnableSRGBRead( SHADER_SAMPLER1, false );
			}

			DECLARE_STATIC_PIXEL_SHADER( gbfast_ps30 );
			SET_STATIC_PIXEL_SHADER_COMBO( GBUFFER_MODE, nGBufferMode );
			SET_STATIC_PIXEL_SHADER( gbfast_ps30 );
		}
		DYNAMIC_STATE
		{
			bool bPropMode = GetIntParam( PROP_MODE, params, 0 ) > 0;

			if ( bPropMode )
			{
				SetHWMorphVertexShaderState( VERTEX_SHADER_SHADER_SPECIFIC_CONST_6, VERTEX_SHADER_SHADER_SPECIFIC_CONST_7, SHADER_VERTEXTEXTURE_SAMPLER0 );
			}

			DECLARE_DYNAMIC_VERTEX_SHADER( gbfast_vs30 );
			SET_DYNAMIC_VERTEX_SHADER_COMBO( SKINNING, bPropMode ? pShaderAPI->GetCurrentNumBones() > 0 : 0 );
			SET_DYNAMIC_VERTEX_SHADER_COMBO( MORPHING, bPropMode ? pShaderAPI->IsHWMorphingEnabled() : 0 );
			SET_DYNAMIC_VERTEX_SHADER_COMBO( COMPRESSED_VERTS, bPropMode ? ( int ) vertexCompression : 0 );
			SET_DYNAMIC_VERTEX_SHADER( gbfast_vs30 );

			if ( bAlphaClip )
			{
				BindTexture( SHADER_SAMPLER0, BASETEXTURE, FRAME );

				float vAlphaRef[4] = { 0.7f, 0.7f, 0.7f, 0.7f };
				if ( ALPHATESTREFERENCE != -1 && params[ALPHATESTREFERENCE]->GetFloatValue() > 0.0f )
				{
					vAlphaRef[0] = vAlphaRef[1] = vAlphaRef[2] = vAlphaRef[3] = params[ALPHATESTREFERENCE]->GetFloatValue();
				}
				pShaderAPI->SetPixelShaderConstant( 0, vAlphaRef, 1 );
			}

			DECLARE_DYNAMIC_PIXEL_SHADER( gbfast_ps30 );
			SET_DYNAMIC_PIXEL_SHADER_COMBO( ALPHACLIP, bAlphaClip );
			SET_DYNAMIC_PIXEL_SHADER( gbfast_ps30 );

			if ( nTreeSwayMode != 0 )
			{
				float flParams[16];

				flParams[0] = pShaderAPI->CurrentTime();
				Vector windDir = pShaderAPI->GetVectorRenderingParameter( VECTOR_RENDERPARM_WIND_DIRECTION );
				flParams[1] = windDir.x;
				flParams[2] = windDir.y;
				flParams[3] = 0.0f;

				flParams[4] = GetFloatParam( TREESWAYSCRUMBLEFALLOFFEXP, params, 1.0f );
				flParams[5] = GetFloatParam( TREESWAYFALLOFFEXP, params, 1.0f );
				flParams[6] = GetFloatParam( TREESWAYSCRUMBLESPEED, params, 3.0f );
				flParams[7] = GetFloatParam( TREESWAYSPEEDHIGHWINDMULTIPLIER, params, 2.0f );

				flParams[8] = GetFloatParam( TREESWAYHEIGHT, params, 1000.0f );
				flParams[9] = GetFloatParam( TREESWAYSTARTHEIGHT, params, 0.1f );
				flParams[10] = GetFloatParam( TREESWAYRADIUS, params, 300.0f );
				flParams[11] = GetFloatParam( TREESWAYSTARTRADIUS, params, 0.2f );

				flParams[12] = GetFloatParam( TREESWAYSPEED, params, 1.0f );
				flParams[13] = GetFloatParam( TREESWAYSTRENGTH, params, 10.0f );
				flParams[14] = GetFloatParam( TREESWAYSCRUMBLEFREQUENCY, params, 12.0f );
				flParams[15] = GetFloatParam( TREESWAYSCRUMBLESTRENGTH, params, 10.0f );
				pShaderAPI->SetVertexShaderConstant( VERTEX_SHADER_SHADER_SPECIFIC_CONST_2, flParams, 4 );

				float flLerpParams[4];
				flLerpParams[0] = GetFloatParam( TREESWAYSPEEDLERPSTART, params, 3.0f );
				flLerpParams[1] = GetFloatParam( TREESWAYSPEEDLERPEND, params, 6.0f );
				flLerpParams[2] = 0.0f;
				flLerpParams[3] = 0.0f;
				pShaderAPI->SetVertexShaderConstant( VERTEX_SHADER_SHADER_SPECIFIC_CONST_9, flLerpParams, 1 );
			}

			ITexture *pBumpTexture = params[BUMPMAP]->IsDefined() ? params[BUMPMAP]->GetTextureValue() : NULL;
			if ( pBumpTexture )
				BindTexture( SHADER_SAMPLER1, pBumpTexture, -1 );
			else
				pShaderAPI->BindStandardTexture( SHADER_SAMPLER1, TEXTURE_NORMALMAP_FLAT );

			Vector4D vParms;
			vParms.x = 0.694f;
			vParms.y = 0.0f;
			vParms.z = 0.0f;
			vParms.w = 0.0f;

			if ( bAlphaClip )
			{
				BindTexture( SHADER_SAMPLER0, BASETEXTURE, FRAME );
				if ( ALPHATESTREFERENCE != -1 && params[ALPHATESTREFERENCE]->GetFloatValue() > 0.0f )
				{
					vParms.x = params[ALPHATESTREFERENCE]->GetFloatValue();
				}
			}
			pShaderAPI->SetPixelShaderConstant( 0, vParms.Base(), 1 );
		}
		Draw();
	}
END_SHADER
