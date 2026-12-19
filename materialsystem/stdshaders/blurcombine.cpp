//========= Copyright Valve Corporation, All rights reserved. ============//
//
// Purpose: Combines the frame with the blurred bloom texture
//
//=============================================================================//

#include "BaseVSShader.h"

#include "screenspaceeffect_vs30.inc"
#include "blurcombine_ps30.inc"

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

ConVar r_bloom_ng_blurrad( "r_bloom_ng_blurrad", "1", 0, "Bloom blur radius multiplier." );
static ConVar r_bloom_ng_extrabloomy( "r_bloom_ng_extrabloomy", "0", 0, "Use custom channel weights when combining bloom passes." );
static ConVar r_bloom_ng_bloomyscale_r( "r_bloom_ng_bloomyscale_r", "0.75" );
static ConVar r_bloom_ng_bloomyscale_g( "r_bloom_ng_bloomyscale_g", "0.75" );
static ConVar r_bloom_ng_bloomyscale_b( "r_bloom_ng_bloomyscale_b", "0.75" );
static ConVar r_bloom_ng_bloomyscale_a( "r_bloom_ng_bloomyscale_a", "1" );

BEGIN_VS_SHADER_FLAGS( blurcombine, "Help for blurcombine", SHADER_NOT_EDITABLE )

	BEGIN_SHADER_PARAMS
		SHADER_PARAM( BLOOMTEXTURE, SHADER_PARAM_TYPE_TEXTURE, "", "" )
		SHADER_PARAM( TAKE_AVG, SHADER_PARAM_TYPE_INTEGER, "0", "Always average both bloom textures." )
	END_SHADER_PARAMS

	SHADER_INIT
	{
		if ( params[BASETEXTURE]->IsDefined() )
		{
			LoadTexture( BASETEXTURE );
		}
		if ( params[BLOOMTEXTURE]->IsDefined() )
		{
			LoadTexture( BLOOMTEXTURE );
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

	SHADER_DRAW
	{
		SHADOW_STATE
		{
			pShaderShadow->EnableDepthWrites( false );
			pShaderShadow->EnableTexture( SHADER_SAMPLER0, true );
			pShaderShadow->EnableTexture( SHADER_SAMPLER1, true );
			int fmt = VERTEX_POSITION;
			pShaderShadow->VertexShaderVertexFormat( fmt, 1, 0, 0 );
			pShaderShadow->EnableSRGBWrite( true );

			DECLARE_STATIC_VERTEX_SHADER( screenspaceeffect_vs30 );
			SET_STATIC_VERTEX_SHADER( screenspaceeffect_vs30 );

			DECLARE_STATIC_PIXEL_SHADER( blurcombine_ps30 );
			SET_STATIC_PIXEL_SHADER( blurcombine_ps30 );
		}

		DYNAMIC_STATE
		{
			BindTexture( SHADER_SAMPLER0, BASETEXTURE, -1 );
			BindTexture( SHADER_SAMPLER1, BLOOMTEXTURE, -1 );

			ITexture *pSrcTexture = params[BASETEXTURE]->GetTextureValue();
			ITexture *pBloomTexture = params[BLOOMTEXTURE]->GetTextureValue();
			float vTexelSizes[4];
			vTexelSizes[0] = 1.0 / pSrcTexture->GetActualWidth();
			vTexelSizes[1] = 1.0 / pSrcTexture->GetActualHeight();
			vTexelSizes[2] = 1.0 / pBloomTexture->GetActualWidth();
			vTexelSizes[3] = 1.0 / pBloomTexture->GetActualHeight();
			pShaderAPI->SetVertexShaderConstant( VERTEX_SHADER_SHADER_SPECIFIC_CONST_0, vTexelSizes, 1 );

			DECLARE_DYNAMIC_VERTEX_SHADER( screenspaceeffect_vs30 );
			SET_DYNAMIC_VERTEX_SHADER( screenspaceeffect_vs30 );

			const bool average = !r_bloom_ng_extrabloomy.GetBool() || GetIntParam( TAKE_AVG, params, 0 ) > 0;
			if ( !average )
			{
				const float multiplier[4] = {
					r_bloom_ng_bloomyscale_r.GetFloat(), r_bloom_ng_bloomyscale_g.GetFloat(),
					r_bloom_ng_bloomyscale_b.GetFloat(), r_bloom_ng_bloomyscale_a.GetFloat()
				};
				pShaderAPI->SetPixelShaderConstant( 0, multiplier, 1 );
			}

			DECLARE_DYNAMIC_PIXEL_SHADER( blurcombine_ps30 );
			SET_DYNAMIC_PIXEL_SHADER_COMBO( TAKE_AVG, average );
			SET_DYNAMIC_PIXEL_SHADER( blurcombine_ps30 );
		}
		Draw();
	}
END_SHADER
