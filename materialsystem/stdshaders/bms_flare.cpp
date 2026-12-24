//========= Copyright Valve Corporation, All rights reserved. ============//
//
// Purpose: Screen-space lens flare (ghosts and halo)
//
//=============================================================================//

#include "BaseVSShader.h"

#include "screenspaceeffect_vs20.inc"
#include "bms_flare_ps20.inc"
#include "bms_flare_ps20b.inc"

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

BEGIN_VS_SHADER( BMS_Flare, "Help for BMS_Flare" )

	BEGIN_SHADER_PARAMS
		SHADER_PARAM( BASETEXTURE, SHADER_PARAM_TYPE_TEXTURE, "_rt_FullFrameFB", "" )
		SHADER_PARAM( FLARE_DISPERSAL, SHADER_PARAM_TYPE_FLOAT, "1", "" )
		SHADER_PARAM( FLARE_HALO_WIDTH, SHADER_PARAM_TYPE_FLOAT, "1", "" )
		SHADER_PARAM( FLARE_CHROMA_DISTORTIONX, SHADER_PARAM_TYPE_FLOAT, "1", "" )
		SHADER_PARAM( FLARE_CHROMA_DISTORTIONY, SHADER_PARAM_TYPE_FLOAT, "1", "" )
		SHADER_PARAM( FLARE_CHROMA_DISTORTIONZ, SHADER_PARAM_TYPE_FLOAT, "1", "" )
		SHADER_PARAM( FLARE_STEPS, SHADER_PARAM_TYPE_INTEGER, "1", "" )
		SHADER_PARAM( CENTER_FLARE_INTENSITY, SHADER_PARAM_TYPE_FLOAT, "1", "" )
	END_SHADER_PARAMS

	SHADER_INIT_PARAMS()
	{
		if ( !params[FLARE_CHROMA_DISTORTIONX]->IsDefined() )
		{
			params[FLARE_CHROMA_DISTORTIONX]->SetFloatValue( 1.0f );
		}
		if ( !params[CENTER_FLARE_INTENSITY]->IsDefined() )
		{
			params[CENTER_FLARE_INTENSITY]->SetFloatValue( 1.0f );
		}
		if ( !params[FLARE_CHROMA_DISTORTIONY]->IsDefined() )
		{
			params[FLARE_CHROMA_DISTORTIONY]->SetFloatValue( 1.0f );
		}
		if ( !params[FLARE_CHROMA_DISTORTIONZ]->IsDefined() )
		{
			params[FLARE_CHROMA_DISTORTIONZ]->SetFloatValue( 1.0f );
		}
		if ( !params[FLARE_DISPERSAL]->IsDefined() )
		{
			params[FLARE_DISPERSAL]->SetFloatValue( 1.0f );
		}
		if ( !params[FLARE_HALO_WIDTH]->IsDefined() )
		{
			params[FLARE_HALO_WIDTH]->SetFloatValue( 1.0f );
		}
		if ( !params[FLARE_STEPS]->IsDefined() )
		{
			params[FLARE_STEPS]->SetIntValue( 6 );
		}
	}

	SHADER_FALLBACK
	{
		if ( g_pHardwareConfig->GetDXSupportLevel() < 90 )
		{
			return "Wireframe";
		}
		return 0;
	}

	SHADER_INIT
	{
		if ( params[BASETEXTURE]->IsDefined() )
		{
			LoadTexture( BASETEXTURE );
		}
	}

	SHADER_DRAW
	{
		SHADOW_STATE
		{
			pShaderShadow->EnableTexture( SHADER_SAMPLER0, true );
			int fmt = VERTEX_POSITION;
			pShaderShadow->VertexShaderVertexFormat( fmt, 1, 0, 0 );
			pShaderShadow->EnableSRGBWrite( true );

			DECLARE_STATIC_VERTEX_SHADER( screenspaceeffect_vs20 );
			SET_STATIC_VERTEX_SHADER( screenspaceeffect_vs20 );

			if ( g_pHardwareConfig->SupportsPixelShaders_2_b() )
			{
				DECLARE_STATIC_PIXEL_SHADER( bms_flare_ps20b );
				SET_STATIC_PIXEL_SHADER_COMBO( NSAMPLES, clamp( params[FLARE_STEPS]->GetIntValue(), 0, 10 ) );
				SET_STATIC_PIXEL_SHADER( bms_flare_ps20b );
			}
			else
			{
				DECLARE_STATIC_PIXEL_SHADER( bms_flare_ps20 );
				SET_STATIC_PIXEL_SHADER_COMBO( NSAMPLES, clamp( params[FLARE_STEPS]->GetIntValue(), 0, 6 ) );
				SET_STATIC_PIXEL_SHADER( bms_flare_ps20 );
			}
		}

		DYNAMIC_STATE
		{
			pShaderAPI->SetDefaultState();

			BindTexture( SHADER_SAMPLER0, BASETEXTURE, -1 );

			DECLARE_DYNAMIC_VERTEX_SHADER( screenspaceeffect_vs20 );
			SET_DYNAMIC_VERTEX_SHADER( screenspaceeffect_vs20 );

			if ( g_pHardwareConfig->SupportsPixelShaders_2_b() )
			{
				DECLARE_DYNAMIC_PIXEL_SHADER( bms_flare_ps20b );
				SET_DYNAMIC_PIXEL_SHADER( bms_flare_ps20b );
			}
			else
			{
				DECLARE_DYNAMIC_PIXEL_SHADER( bms_flare_ps20 );
				SET_DYNAMIC_PIXEL_SHADER( bms_flare_ps20 );
			}

			float vFlareParams[4] = {
				params[FLARE_DISPERSAL]->GetFloatValue(),
				params[FLARE_HALO_WIDTH]->GetFloatValue(),
				params[CENTER_FLARE_INTENSITY]->GetFloatValue(),
				0.0f
			};
			pShaderAPI->SetPixelShaderConstant( 0, vFlareParams, 1 );

			float vChromaDistortion[4] = {
				params[FLARE_CHROMA_DISTORTIONX]->GetFloatValue(),
				params[FLARE_CHROMA_DISTORTIONY]->GetFloatValue(),
				params[FLARE_CHROMA_DISTORTIONZ]->GetFloatValue(),
				0.0f
			};
			pShaderAPI->SetPixelShaderConstant( 1, vChromaDistortion, 1 );
		}
		Draw();
	}
END_SHADER
