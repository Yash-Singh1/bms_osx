//========= Copyright Valve Corporation, All rights reserved. ============//
//
// Purpose: 
//
//=============================================================================
#include "cbase.h"

extern bool g_bUseCustomAutoExposureMin;
extern bool g_bUseCustomAutoExposureMax;
extern bool g_bUseCustomBloomScale;
extern float g_flCustomAutoExposureMin;
extern float g_flCustomAutoExposureMax;
extern float g_flCustomBloomScale;
extern float g_flCustomBloomScaleMinimum;
extern bool g_bUseNextGenBloom;
extern bool g_bUseCustomBloomNextGen_Threshold;
extern float g_fCustomBloomNextGen_Threshold;
extern bool g_bUseCustomBloomNextGen_tintExponent;
extern float g_fCustomBloomNextGen_r;
extern float g_fCustomBloomNextGen_g;
extern float g_fCustomBloomNextGen_b;
extern float g_fCustomBloomNextGen_exponent;

EHANDLE g_hTonemapControllerInUse = NULL;

//-----------------------------------------------------------------------------
// Purpose: 
//-----------------------------------------------------------------------------
class C_EnvTonemapController : public C_BaseEntity
{
	DECLARE_CLASS( C_EnvTonemapController, C_BaseEntity );
public:
	DECLARE_CLIENTCLASS();

	C_EnvTonemapController();
	~C_EnvTonemapController();
	virtual void	OnDataChanged( DataUpdateType_t updateType );

private:
	bool m_bUseCustomAutoExposureMin;
	bool m_bUseCustomAutoExposureMax;
	bool m_bUseCustomBloomScale;
	float m_flCustomAutoExposureMin;
	float m_flCustomAutoExposureMax;
	float m_flCustomBloomScale;
	float m_flCustomBloomScaleMinimum;
	bool m_bUseNextGenBloom;
	bool m_bUseCustomBloomNextGen_Threshold;
	float m_fCustomBloomNextGen_Threshold;
	bool m_bUseCustomBloomNextGen_tintExponent;
	float m_fCustomBloomNextGen_r;
	float m_fCustomBloomNextGen_g;
	float m_fCustomBloomNextGen_b;
	float m_fCustomBloomNextGen_exponent;
private:
	C_EnvTonemapController( const C_EnvTonemapController & );
};

IMPLEMENT_CLIENTCLASS_DT( C_EnvTonemapController, DT_EnvTonemapController, CEnvTonemapController )
	RecvPropInt( RECVINFO(m_bUseCustomAutoExposureMin) ),
	RecvPropInt( RECVINFO(m_bUseCustomAutoExposureMax) ),
	RecvPropInt( RECVINFO(m_bUseCustomBloomScale) ),
	RecvPropFloat( RECVINFO(m_flCustomAutoExposureMin) ),
	RecvPropFloat( RECVINFO(m_flCustomAutoExposureMax) ),
	RecvPropFloat( RECVINFO(m_flCustomBloomScale) ),
	RecvPropFloat( RECVINFO(m_flCustomBloomScaleMinimum) ),
	RecvPropInt( RECVINFO(m_bUseNextGenBloom) ),
	RecvPropInt( RECVINFO(m_bUseCustomBloomNextGen_Threshold) ),
	RecvPropFloat( RECVINFO(m_fCustomBloomNextGen_Threshold) ),
	RecvPropInt( RECVINFO(m_bUseCustomBloomNextGen_tintExponent) ),
	RecvPropFloat( RECVINFO(m_fCustomBloomNextGen_r) ),
	RecvPropFloat( RECVINFO(m_fCustomBloomNextGen_g) ),
	RecvPropFloat( RECVINFO(m_fCustomBloomNextGen_b) ),
	RecvPropFloat( RECVINFO(m_fCustomBloomNextGen_exponent) ),
END_RECV_TABLE()

//-----------------------------------------------------------------------------
// Purpose: 
//-----------------------------------------------------------------------------
C_EnvTonemapController::C_EnvTonemapController( void )
{
	m_bUseCustomAutoExposureMin = false;
	m_bUseCustomAutoExposureMax = false;
	m_bUseCustomBloomScale = false;
	m_flCustomAutoExposureMin = 0;
	m_flCustomAutoExposureMax = 0;
	m_flCustomBloomScale = 0.0f;
	m_flCustomBloomScaleMinimum = 0.0f;
	m_bUseNextGenBloom = false;
	m_bUseCustomBloomNextGen_Threshold = false;
	m_fCustomBloomNextGen_Threshold = 0.0001f;
	m_bUseCustomBloomNextGen_tintExponent = false;
	m_fCustomBloomNextGen_r = 1.0f;
	m_fCustomBloomNextGen_g = 1.0f;
	m_fCustomBloomNextGen_b = 1.0f;
	m_fCustomBloomNextGen_exponent = 0.1f;
}

//-----------------------------------------------------------------------------
// Purpose: 
//-----------------------------------------------------------------------------
C_EnvTonemapController::~C_EnvTonemapController( void )
{
	if ( g_hTonemapControllerInUse == this )
	{
		g_bUseCustomAutoExposureMin = false;
		g_bUseCustomAutoExposureMax = false;
		g_bUseCustomBloomScale = false;
		g_bUseNextGenBloom = false;
		g_bUseCustomBloomNextGen_Threshold = false;
		g_bUseCustomBloomNextGen_tintExponent = false;
	}
}

//-----------------------------------------------------------------------------
// Purpose: 
//-----------------------------------------------------------------------------
void C_EnvTonemapController::OnDataChanged( DataUpdateType_t updateType )
{
	BaseClass::OnDataChanged(updateType);

	g_bUseCustomAutoExposureMin = m_bUseCustomAutoExposureMin;
	g_bUseCustomAutoExposureMax = m_bUseCustomAutoExposureMax;
	g_bUseCustomBloomScale = m_bUseCustomBloomScale;
	g_flCustomAutoExposureMin = m_flCustomAutoExposureMin;
	g_flCustomAutoExposureMax = m_flCustomAutoExposureMax;
	g_flCustomBloomScale = m_flCustomBloomScale;
	g_flCustomBloomScaleMinimum = m_flCustomBloomScaleMinimum;

	g_hTonemapControllerInUse = this;

	g_bUseNextGenBloom = m_bUseNextGenBloom;
	g_bUseCustomBloomNextGen_Threshold = m_bUseCustomBloomNextGen_Threshold;
	g_fCustomBloomNextGen_Threshold = m_fCustomBloomNextGen_Threshold;
	g_bUseCustomBloomNextGen_tintExponent = m_bUseCustomBloomNextGen_tintExponent;
	g_fCustomBloomNextGen_r = m_fCustomBloomNextGen_r;
	g_fCustomBloomNextGen_g = m_fCustomBloomNextGen_g;
	g_fCustomBloomNextGen_b = m_fCustomBloomNextGen_b;
	g_fCustomBloomNextGen_exponent = m_fCustomBloomNextGen_exponent;
}

