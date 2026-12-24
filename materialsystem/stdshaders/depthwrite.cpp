//========= Copyright Valve Corporation, All rights reserved. ============//
//
// Purpose: 
//
// $Header: $
// $NoKeywords: $
//=============================================================================//

#include "BaseVSShader.h"
#include "vertexlitgeneric_dx9_helper.h"

#include "depthwrite_ps30.inc"
#include "depthwrite_vs30.inc"

BEGIN_VS_SHADER_FLAGS( DepthWrite, "Help for Depth Write", SHADER_NOT_EDITABLE )

	BEGIN_SHADER_PARAMS
		SHADER_PARAM( ALPHATESTREFERENCE, SHADER_PARAM_TYPE_FLOAT, "", "Alpha reference value" )
		SHADER_PARAM( WRITE_PIXEL, SHADER_PARAM_TYPE_INTEGER, "0", "0: NO 1:Yes Used for shadowmapRT" )
		SHADER_PARAM( SHADOW_MODE, SHADER_PARAM_TYPE_INTEGER, "0", "0: NO 1:Yes Used for polyoffset" )
		SHADER_PARAM( PROP_MODE, SHADER_PARAM_TYPE_INTEGER, "0", " 0: Brush 1: Prop" )

		// vertexlitgeneric tree sway animation control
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

		if ( IS_FLAG_SET( MATERIAL_VAR_ALPHATEST ) && !params[BASETEXTURETRANSFORM]->IsDefined() )
		{
			VMatrix mat;
			params[BASETEXTURETRANSFORM]->SetMatrixValue( mat );
		}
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
		int nTreeSwayMode = r_treesway_force_off.GetBool() ? 0 : GetIntParam( TREESWAY, params, 0 );
		nTreeSwayMode = clamp( nTreeSwayMode, 0, 2 );
		bool bWriteColor = GetIntParam( WRITE_PIXEL, params, 0 ) > 0;

		SHADOW_STATE
		{
			bool bPropMode = GetIntParam( PROP_MODE, params, 0 ) > 0;

			// Set stream format (note that this shader supports compression)
			unsigned int flags = VERTEX_POSITION | VERTEX_FORMAT_COMPRESSED;
			int nTexCoordCount = 1;
			int userDataSize = 0;
			pShaderShadow->VertexShaderVertexFormat( flags, nTexCoordCount, NULL, userDataSize );

			// Bias primitives when rendering into shadow map so we get slope-scaled depth bias
			// rather than having to apply a constant bias in the filtering shader later
			pShaderShadow->EnablePolyOffset( SHADER_POLYOFFSET_SHADOW_BIAS );

			if ( bWriteColor )
			{
				pShaderShadow->EnableColorWrites( true );
			}
			pShaderShadow->EnableAlphaWrites( false );

			// Turn off srgb writes to color depth buffer
			pShaderShadow->EnableSRGBWrite( false );

			// Don't backface cull unless alpha clipping, since this can cause artifacts when the
			// geometry is clipped by the flashlight near plane
			// If a material was already marked nocull, don't cull it
			pShaderShadow->EnableCulling( IS_FLAG_SET(MATERIAL_VAR_ALPHATEST) && !IS_FLAG_SET(MATERIAL_VAR_NOCULL) );

			SET_FLAGS2( MATERIAL_VAR2_USES_VERTEXID );

			DECLARE_STATIC_VERTEX_SHADER( depthwrite_vs30 );
			SET_STATIC_VERTEX_SHADER_COMBO( PROP_MODE, ( int ) ( bPropMode ) );
			SET_STATIC_VERTEX_SHADER_COMBO( TREESWAY, nTreeSwayMode );
			SET_STATIC_VERTEX_SHADER( depthwrite_vs30 );

			if ( bAlphaClip || g_pHardwareConfig->PlatformRequiresNonNullPixelShaders() || bWriteColor )
			{
				if ( bAlphaClip )
				{
					pShaderShadow->EnableTexture( SHADER_SAMPLER0, true );
					pShaderShadow->EnableSRGBRead( SHADER_SAMPLER0, true );
					pShaderShadow->EnableTexture( SHADER_SAMPLER1, true );
					pShaderShadow->EnableSRGBRead( SHADER_SAMPLER1, false );
				}

				DECLARE_STATIC_PIXEL_SHADER( depthwrite_ps30 );
				SET_STATIC_PIXEL_SHADER_COMBO( ALPHACLIP, bAlphaClip );
				SET_STATIC_PIXEL_SHADER_COMBO( WRITECOLOR, bWriteColor );
				SET_STATIC_PIXEL_SHADER( depthwrite_ps30 );
			}
		}
		DYNAMIC_STATE
		{
			bool bPropMode = GetIntParam( PROP_MODE, params, 0 ) > 0;
			SetVertexShaderTextureTransform( VERTEX_SHADER_SHADER_SPECIFIC_CONST_0, BASETEXTURETRANSFORM );

			if ( bPropMode )
			{
				SetHWMorphVertexShaderState( VERTEX_SHADER_SHADER_SPECIFIC_CONST_6, VERTEX_SHADER_SHADER_SPECIFIC_CONST_7, SHADER_VERTEXTEXTURE_SAMPLER0 );
			}

			DECLARE_DYNAMIC_VERTEX_SHADER( depthwrite_vs30 );
			SET_DYNAMIC_VERTEX_SHADER_COMBO( COMPRESSED_VERTS, bPropMode ? ( int ) vertexCompression : 0 );
			SET_DYNAMIC_VERTEX_SHADER_COMBO( SKINNING, bPropMode ? pShaderAPI->GetCurrentNumBones() > 0 : 0 );
			SET_DYNAMIC_VERTEX_SHADER_COMBO( MORPHING, bPropMode ? pShaderAPI->IsHWMorphingEnabled() : 0 );
			SET_DYNAMIC_VERTEX_SHADER( depthwrite_vs30 );

			if ( bAlphaClip || g_pHardwareConfig->PlatformRequiresNonNullPixelShaders() || bWriteColor )
			{
				DECLARE_DYNAMIC_PIXEL_SHADER( depthwrite_ps30 );
				SET_DYNAMIC_PIXEL_SHADER( depthwrite_ps30 );
			}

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

			ShaderViewport_t viewport;
			pShaderAPI->GetViewports( &viewport, 1 );

#ifdef _MSC_VER
			Vector4D vParms;
			vParms.x = 0.694f;
			vParms.y = viewport.m_flMinZ;
			vParms.z = viewport.m_flMaxZ;
			vParms.w = 0.0f;
#else
			float vParms[4] = { 0.694f, 0.0f, 0.0f, 0.0f };
			vParms[1] = viewport.m_flMinZ;
			vParms[2] = viewport.m_flMaxZ;
#endif

			if ( bAlphaClip )
			{
				BindTexture( SHADER_SAMPLER0, BASETEXTURE, FRAME );
				if ( ALPHATESTREFERENCE != -1 && ( params[ALPHATESTREFERENCE]->GetFloatValue() > 0.0f ) )
				{
					vParms[0] = params[ALPHATESTREFERENCE]->GetFloatValue();
				}
			}
			else
			{
				vParms[0] = -9000.0f;
			}

#ifdef _MSC_VER
			pShaderAPI->SetPixelShaderConstant( 0, vParms.Base(), 4 );
#else
			pShaderAPI->SetPixelShaderConstant( 0, vParms, 1 );
#endif
		}	// DYNAMIC_STATE

		Draw( );
	}
END_SHADER
