//========= Copyright Crowbar Collective, All rights reserved. ============//
//
// Purpose: Material proxy: feeds the client mode's chromatic aberration and geiger noise
//			parameters to the post-process material.
//
//=============================================================================//

#include "cbase.h"
#include "iclientmode.h"
#include "materialsystem/imaterialproxy.h"
#include "materialsystem/imaterial.h"
#include "materialsystem/imaterialvar.h"
#if defined( PLATFORM_64BITS ) || ( defined( BMS_WIN32 ) && defined( CLIENT_DLL ) && defined( _M_IX86 ) )
#include "clientmode_bmsnormal.h"
#endif

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

extern IClientMode *GetClientModeNormal();
extern ConVar mat_chromatic_damage_enable;
extern ConVar mat_geiger_noise_enable;

#if !defined( PLATFORM_64BITS ) && !( defined( BMS_WIN32 ) && defined( CLIENT_DLL ) && defined( _M_IX86 ) )
// Layout stand-in for ClientModeBlackMesaNormal (TU 200), which this tree does not define
struct ClientModeBlackMesaPostProcess_t
{
#ifdef _WIN32
	byte	m_pad0[0x428];
#else
	byte	m_pad0[0x828];
#endif
	float	m_flNoiseStrength;
	byte	m_pad1[0x30];
	float	m_flNoiseLuminanceWeight;
	byte	m_pad2[0x30];
	float	m_flChromaticStrength;
	byte	m_pad3[0x30];
	float	m_flChromaticLensDistortion;
	byte	m_pad4[0x30];
	float	m_flChromaticCubicDistortion;
};
#endif

class CBMSPostProcessProxy : public IMaterialProxy
{
public:
	CBMSPostProcessProxy()
	{
		m_pChromaticEnable = m_pChromaticCubicDistortion = m_pChromaticLensDistortion = m_pChromaticStrength = NULL;
		m_pNoiseEnable = m_pNoiseStrength = m_pNoiseLuminanceWeight = NULL;
	}

	virtual bool Init( IMaterial *pMaterial, KeyValues *pKeyValues );
	virtual void OnBind( void *pC_BaseEntity );
	virtual void Release( void ) { delete this; }
	virtual IMaterial *GetMaterial();

private:
	IMaterialVar	*m_pChromaticEnable;
	IMaterialVar	*m_pChromaticCubicDistortion;
	IMaterialVar	*m_pChromaticLensDistortion;
	IMaterialVar	*m_pChromaticStrength;
	IMaterialVar	*m_pNoiseEnable;
	IMaterialVar	*m_pNoiseStrength;
	IMaterialVar	*m_pNoiseLuminanceWeight;
};

bool CBMSPostProcessProxy::Init( IMaterial *pMaterial, KeyValues *pKeyValues )
{
	bool bFound = false;

	m_pChromaticEnable = pMaterial->FindVar( "$CHROMATIC_ENABLE", &bFound, false );
	if ( bFound )
	{
		m_pChromaticCubicDistortion = pMaterial->FindVar( "$CHROMATIC_CUBIC_DISTORTION", &bFound, false );
		if ( bFound )
		{
			m_pChromaticLensDistortion = pMaterial->FindVar( "$CHROMATIC_LENS_DISTORTION", &bFound, false );
			if ( bFound )
			{
				m_pChromaticStrength = pMaterial->FindVar( "$CHROMATIC_STRENGTH", &bFound, false );
				if ( bFound )
				{
					m_pNoiseEnable = pMaterial->FindVar( "$NOISE_ENABLE", &bFound, false );
					if ( bFound )
					{
						m_pNoiseStrength = pMaterial->FindVar( "$NOISE_STRENGTH", &bFound, false );
						if ( bFound )
						{
							m_pNoiseLuminanceWeight = pMaterial->FindVar( "$NOISE_LUMINANCE_WEIGHT", &bFound, false );
						}
					}
				}
			}
		}
	}

	return bFound;
}

IMaterial *CBMSPostProcessProxy::GetMaterial()
{
	if ( m_pChromaticCubicDistortion )
		return m_pChromaticCubicDistortion->GetOwningMaterial();

	return NULL;
}

#line 101
void CBMSPostProcessProxy::OnBind( void *pC_BaseEntity )
{
#if defined( PLATFORM_64BITS ) || ( defined( BMS_WIN32 ) && defined( CLIENT_DLL ) && defined( _M_IX86 ) )
#ifdef PLATFORM_64BITS
	ClientModeBlackMesaNormal *pMode = GetClientModeBlackMesaNormal();
#else
	ClientModeBlackMesaNormal *pMode = static_cast< ClientModeBlackMesaNormal * >( GetClientModeNormal() );
#endif

	if ( m_pChromaticEnable )
	{
		m_pChromaticEnable->SetFloatValue( (unsigned int)mat_chromatic_damage_enable.GetBool() );
	}

	if ( m_pChromaticCubicDistortion )
	{
		m_pChromaticCubicDistortion->SetFloatValue( pMode ? pMode->GetPostProcessValue( BMS_POSTPROCESS_DAMAGE_SHIFT_X ) : 0.0f );
	}

	if ( m_pChromaticLensDistortion )
	{
		m_pChromaticLensDistortion->SetFloatValue( pMode ? pMode->GetPostProcessValue( BMS_POSTPROCESS_DAMAGE_SHIFT_Y ) : 0.0f );
	}

	if ( m_pChromaticStrength )
	{
		m_pChromaticStrength->SetFloatValue( pMode ? pMode->GetPostProcessValue( BMS_POSTPROCESS_DAMAGE_FLASH ) : 0.0f );
	}

	if ( m_pNoiseEnable )
	{
		m_pNoiseEnable->SetFloatValue( (unsigned int)mat_geiger_noise_enable.GetBool() );
	}

	if ( m_pNoiseStrength )
	{
		m_pNoiseStrength->SetFloatValue( pMode ? pMode->GetPostProcessValue( BMS_POSTPROCESS_GEIGER_NOISE ) : 0.0f );
	}

	if ( m_pNoiseLuminanceWeight )
	{
		m_pNoiseLuminanceWeight->SetFloatValue( pMode ? pMode->GetPostProcessValue( BMS_POSTPROCESS_GEIGER_GRAIN ) : 0.0f );
	}
#else
#line 103
	ClientModeBlackMesaPostProcess_t *pMode = (ClientModeBlackMesaPostProcess_t *)GetClientModeNormal();

	if ( m_pChromaticEnable )
	{
		m_pChromaticEnable->SetFloatValue( (unsigned int)mat_chromatic_damage_enable.GetBool() );
	}

	if ( m_pChromaticCubicDistortion )
	{
		m_pChromaticCubicDistortion->SetFloatValue( pMode ? pMode->m_flChromaticCubicDistortion : 0.0f );
	}

	if ( m_pChromaticLensDistortion )
	{
		m_pChromaticLensDistortion->SetFloatValue( pMode ? pMode->m_flChromaticLensDistortion : 0.0f );
	}

	if ( m_pChromaticStrength )
	{
		m_pChromaticStrength->SetFloatValue( pMode ? pMode->m_flChromaticStrength : 0.0f );
	}

	if ( m_pNoiseEnable )
	{
		m_pNoiseEnable->SetFloatValue( (unsigned int)mat_geiger_noise_enable.GetBool() );
	}

	if ( m_pNoiseStrength )
	{
		m_pNoiseStrength->SetFloatValue( pMode ? pMode->m_flNoiseStrength : 0.0f );
	}

	if ( m_pNoiseLuminanceWeight )
	{
		m_pNoiseLuminanceWeight->SetFloatValue( pMode ? pMode->m_flNoiseLuminanceWeight : 0.0f );
	}
#endif
}

#line 141
EXPOSE_INTERFACE( CBMSPostProcessProxy, IMaterialProxy, "BMSPostProcessProxy" IMATERIAL_PROXY_INTERFACE_VERSION );
