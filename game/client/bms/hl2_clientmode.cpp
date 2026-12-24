//========= Copyright Valve Corporation, All rights reserved. ============//
//
// Purpose: Black Mesa's client mode and mode manager.
//
//=============================================================================//
#include "cbase.h"
#include "ivmodemanager.h"
#include "clientmode_bmsnormal.h"
#include "panelmetaclassmgr.h"
#include "hud.h"
#include "hudelement.h"
#include "hud_macros.h"
#include "iinput.h"
#include "ienginevgui.h"
#include "baseviewport.h"
#include "spectatorgui.h"
#include "viewport_panel_names.h"
#include "c_bms_player.h"
#include "bms_weapon_base.h"
#include "cdll_bounded_cvars.h"
#include "materialsystem/imaterialsystemhardwareconfig.h"
#include <vgui/IInput.h>
#include <vgui_controls/AnimationController.h>
#include <vgui_controls/EditablePanel.h>

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

#define SCREEN_FILE		"scripts/vgui_screens.txt"

// TU 282 (scoreboard) and TU 285 (spectator panel): only what this file uses
class CBlackMesaScoreboardDialog : public vgui::EditablePanel, public IViewPortPanel, public CGameEventListener
{
public:
	CBlackMesaScoreboardDialog( IViewPort *pViewPort );
	bool OnMouseWheel( int delta );

	virtual const char *GetName( void );
	virtual void SetData( KeyValues *data );
	virtual void Reset();
	virtual void Update();
	virtual bool NeedsUpdate( void );
	virtual bool HasInputElements( void );
	virtual void ShowPanel( bool bShow );
	virtual vgui::VPANEL GetVPanel( void );
	virtual bool IsVisible();
	virtual void SetParent( vgui::VPANEL parent );
	virtual GameActionSet_t GetPreferredActionSet();
	virtual void FireGameEvent( IGameEvent *event );

private:
#ifdef _MSC_VER
	byte	m_Data[0x3d0 - 0x19c];
#else
	byte	m_Data[0x550 - 0x19c];
#endif
};

#ifdef PLATFORM_64BITS
#include "bms_spectatorgui.h"
IViewPortPanel *CreateBlackMesaScoreboard( IViewPort *pViewPort );	// init_0282.cpp
#else
class CBlackMesaSpectatorGUI : public CSpectatorGUI
{
public:
	CBlackMesaSpectatorGUI( IViewPort *pViewPort );

private:
#ifdef _MSC_VER
	byte	m_Data[0x204 - 0x1b0];
#else
	byte	m_Data[0x200 - 0x1b0];
#endif
};
#endif

//-----------------------------------------------------------------------------
// Purpose: this is the viewport that contains all the hud elements
//-----------------------------------------------------------------------------
class CHudViewport : public CBaseViewport
{
private:
	DECLARE_CLASS_SIMPLE( CHudViewport, CBaseViewport );

protected:
	virtual void ApplySchemeSettings( vgui::IScheme *pScheme )
	{
		BaseClass::ApplySchemeSettings( pScheme );

		gHUD.InitColors( pScheme );

#ifdef _MSC_VER
		Panel::SetPaintBackgroundEnabled( false );
#else
		SetPaintBackgroundEnabled( false );
#endif
	}

	virtual IViewPortPanel *CreatePanelByName( const char *szPanelName )
	{
		IViewPortPanel* newpanel = NULL;

		if ( Q_strcmp( PANEL_SCOREBOARD, szPanelName ) == 0 )
		{
#ifdef PLATFORM_64BITS
			newpanel = CreateBlackMesaScoreboard( this );
#else
			newpanel = new CBlackMesaScoreboardDialog( this );
#endif
			return newpanel;
		}
		else if ( Q_strcmp( PANEL_SPECGUI, szPanelName ) == 0 )
		{
			newpanel = new CBlackMesaSpectatorGUI( this );
			return newpanel;
		}

		return BaseClass::CreatePanelByName( szPanelName ); 
	}
};

int ClientModeBlackMesaNormal::HudElementKeyInput( int down, ButtonCode_t keynum, const char *pszCurrentBinding )
{
	return 1;
}

void ClientModeBlackMesaNormal::UnknownVirtual56()
{
}

void ClientModeBlackMesaNormal::SetServerName( wchar_t *name )
{
	V_wcsncpy( m_wszServerName, name, sizeof( m_wszServerName ) );
}

void ClientModeBlackMesaNormal::SetMapName( wchar_t *name )
{
	V_wcsncpy( m_wszMapName, name, sizeof( m_wszMapName ) );
}

void ClientModeBlackMesaNormal::InitViewport()
{
	m_pViewport = new CHudViewport();
	m_pViewport->Start( gameuifuncs, gameeventmanager );
}

ConVar default_fov( "default_fov", "75", FCVAR_DEVELOPMENTONLY|FCVAR_CHEAT );
ConVar fov_desired( "fov_desired", "90", FCVAR_ARCHIVE|FCVAR_USERINFO, "Sets the base field-of-view.", true, 20.0f, true, 120.0f );
ConVar v_viewmodel_fov( "viewmodel_fov_override", "-1", FCVAR_DEVELOPMENTONLY|FCVAR_CHEAT );
ConVar cl_pickup_colorcorrection( "cl_pickup_colorcorrection", "1", FCVAR_ARCHIVE, "If enabled, performs color correction effects on item pickup." );
ConVar mat_geiger_noise_enable( "mat_geiger_noise_enable", "1", FCVAR_ARCHIVE );
ConVar mat_chromatic_damage_enable( "mat_chromatic_damage_enable", "1", FCVAR_ARCHIVE );
ConVar mat_dof_near_blur_depth( "mat_dof_near_blur_depth", "0.1", FCVAR_CHEAT );
ConVar mat_dof_focal_plane_depth( "mat_dof_focal_plane_depth", "0.2", FCVAR_CHEAT );
ConVar mat_dof_far_blur_depth( "mat_dof_far_blur_depth", "0.5", FCVAR_CHEAT );
ConVar mat_dof_blur_cutoff_depth( "mat_dof_blur_cutoff_depth", "0.9", FCVAR_CHEAT );

IClientMode *g_pClientMode = NULL;

static CDllDemandLoader g_GameUI( "gameui" );

ConVar cl_viewmodelfov( "cl_viewmodelfov", "50", FCVAR_DEVELOPMENTONLY );

static ClientModeBlackMesaNormal g_ClientModeNormal;

float ClientModeBlackMesaNormal::GetViewModelFOV( void )
{
	if ( v_viewmodel_fov.GetFloat() >= 0.0f )
		return v_viewmodel_fov.GetFloat();

	C_BlackMesaPlayer *pPlayer = C_BlackMesaPlayer::GetLocalBlackMesaPlayer();
	if ( pPlayer )
	{
		C_BlackMesaBaseWeapon *pWeapon = pPlayer->GetActiveBlackMesaWeapon();
		if ( pWeapon )
			return pWeapon->GetWeaponFov();
	}

	return 75.0f;
}

void __MsgFunc_Geiger( bf_read &msg )
{
	g_ClientModeNormal.m_flGeigerRange = msg.ReadByte() << 2;
}

IClientMode *GetClientModeNormal()
{
	return &g_ClientModeNormal;
}

ClientModeBlackMesaNormal *GetClientModeBlackMesaNormal()
{
	return &g_ClientModeNormal;
}

void ClientModeBlackMesaNormal::UpdatePickupFades( void )
{
	if ( !GetLocalOrObservedPlayer() )
	{
		m_flMedkitCCWeight = 0.0f;
		m_flBatteryCCWeight = 0.0f;
		return;
	}

	m_flMedkitCCWeight = m_MedkitCCInterp.Interp( gpGlobals->curtime );
	m_flBatteryCCWeight = m_BatteryCCInterp.Interp( gpGlobals->curtime );
}

void ClientModeBlackMesaNormal::UpdatePickupColorCorrection( void )
{
	if ( !cl_pickup_colorcorrection.GetBool() )
		return;

	if ( m_hMedkitCC )
	{
		g_pColorCorrectionMgr->SetColorCorrectionWeight( m_hMedkitCC, m_flMedkitCCWeight );
	}

	if ( m_hBatteryCC )
	{
		g_pColorCorrectionMgr->SetColorCorrectionWeight( m_hBatteryCC, m_flBatteryCCWeight );
	}
}

void ClientModeBlackMesaNormal::SetGeigerRange( float flRange )
{
	m_flGeigerRange = flRange;
}

bool ClientModeBlackMesaNormal::IsPostProcessActive( void )
{
	for ( int i = BMS_POSTPROCESS_COUNT - 1; i >= 0; i-- )
	{
		if ( fabs( m_PostProcess[i].m_flValue ) > FLT_EPSILON )
			return true;
	}

	return false;
}

void ClientModeBlackMesaNormal::OnPlayerDamaged( void )
{
	m_PostProcess[BMS_POSTPROCESS_DAMAGE_FLASH].m_Fades.AddToTail( { 0.3f, 0.3f, 1.0f, 0.0f } );
	float flX = RandomFloat( -0.15f, 0.15f );
	m_PostProcess[BMS_POSTPROCESS_DAMAGE_SHIFT_X].m_Fades.AddToTail( { 0.3f, 0.3f, flX, 0.0f } );
	float flY = RandomFloat( -0.15f, 0.15f );
	m_PostProcess[BMS_POSTPROCESS_DAMAGE_SHIFT_Y].m_Fades.AddToTail( { 0.3f, 0.3f, flY, 0.0f } );
}

//-----------------------------------------------------------------------------
// Purpose: 
//-----------------------------------------------------------------------------
#if defined( BMS_WIN32 ) && defined( CLIENT_DLL ) && defined( _M_IX86 )
FORCEINLINE
#endif
ClientModeBlackMesaNormal::ClientModeBlackMesaNormal()
{
	m_bFading = false;
	m_wszServerName[0] = 0;
	m_wszMapName[0] = 0;
	m_flGeigerRange = 1000.0f;
	m_flGeigerRangeCurrent = 1000.0f;
}

//-----------------------------------------------------------------------------
// Purpose: If you don't know what a destructor is by now, you are probably going to get fired
//-----------------------------------------------------------------------------
ClientModeBlackMesaNormal::~ClientModeBlackMesaNormal()
{
}

void ClientModeBlackMesaNormal::UpdateGeiger( float flFrameTime )
{
	float flRate = ( m_flGeigerRange < m_flGeigerRangeCurrent ? 2000.0f : 800.0f ) * flFrameTime;
	float flDelta = m_flGeigerRange - m_flGeigerRangeCurrent;
	if ( flRate >= fabs( flDelta ) )
	{
		m_flGeigerRangeCurrent = m_flGeigerRange;
	}
	else
	{
		m_flGeigerRangeCurrent += ( flDelta > 0.0f ? flRate : -flRate );
	}

	float flAmount = clamp( ( m_flGeigerRangeCurrent - 1000.0f ) * -0.001f, 0.0f, 1.0f );
	m_PostProcess[BMS_POSTPROCESS_GEIGER_NOISE].SetValue( 1, flAmount * 2.0f );
	m_PostProcess[BMS_POSTPROCESS_GEIGER_GRAIN].SetValue( 1, Lerp( flAmount, 0.2f, 0.6f ) );
}

#ifdef _MSC_VER
void ClientModeBlackMesaNormal::PostProcessMgr_t::Update( float flFrameTime )
{
	for ( int i = BMS_POSTPROCESS_COUNT - 1; i >= 0; i-- )
	{
		PostProcessChannel_t &channel = m_Channels[i];

		channel.m_flValue = 0.0f;
		for ( int j = channel.m_Values.Count() - 1; j >= 0; j-- )
		{
			channel.m_flValue += channel.m_Values[j];
		}

		for ( int j = channel.m_Fades.Count() - 1; j >= 0; j-- )
		{
			channel.m_Fades[j].m_flTimeLeft -= flFrameTime;

			if ( !( channel.m_flValue > RemapValClamped( channel.m_Fades[j].m_flTimeLeft, 0.0f, channel.m_Fades[j].m_flDuration, channel.m_Fades[j].m_flEnd, channel.m_Fades[j].m_flStart ) ) )
			{
				channel.m_flValue = RemapValClamped( channel.m_Fades[j].m_flTimeLeft, 0.0f, channel.m_Fades[j].m_flDuration, channel.m_Fades[j].m_flEnd, channel.m_Fades[j].m_flStart );
			}

			if ( channel.m_Fades[j].m_flTimeLeft <= 0.0f )
			{
				channel.m_Fades.FastRemove( j );
			}
		}
	}
}

void ClientModeBlackMesaNormal::UpdatePostProcess( void )
{
	if ( g_pMaterialSystemHardwareConfig->GetDXSupportLevel() < 90 )
	{
		m_PostProcess.Clear();
		return;
	}

	if ( !GetLocalOrObservedPlayer() )
	{
		m_PostProcess.Clear();
		return;
	}

	float flFrameTime = MAX( 1e-6f, gpGlobals->frametime );
	UpdateGeiger( flFrameTime );
	m_PostProcess.Update( flFrameTime );
}
#else
void ClientModeBlackMesaNormal::UpdatePostProcess( void )
{
	if ( g_pMaterialSystemHardwareConfig->GetDXSupportLevel() < 90 )
	{
		for ( int i = BMS_POSTPROCESS_COUNT - 1; i >= 0; i-- )
		{
			m_PostProcess[i].m_Fades.RemoveAll();
			m_PostProcess[i].m_Values.RemoveAll();
		}
		return;
	}

	if ( !GetLocalOrObservedPlayer() )
	{
		for ( int i = BMS_POSTPROCESS_COUNT - 1; i >= 0; i-- )
		{
			m_PostProcess[i].m_Fades.RemoveAll();
			m_PostProcess[i].m_Values.RemoveAll();
		}
		return;
	}

	float flFrameTime = MAX( gpGlobals->frametime, 1e-6f );
	UpdateGeiger( flFrameTime );

	for ( int i = BMS_POSTPROCESS_COUNT - 1; i >= 0; i-- )
	{
		PostProcessChannel_t &channel = m_PostProcess[i];

		channel.m_flValue = 0.0f;
		for ( int j = channel.m_Values.Count() - 1; j >= 0; j-- )
		{
			channel.m_flValue += channel.m_Values[j];
		}

		for ( int j = channel.m_Fades.Count() - 1; j >= 0; j-- )
		{
			channel.m_Fades[j].m_flTimeLeft -= flFrameTime;

			float flCur = channel.m_flValue;
			float flFade = RemapValClamped( channel.m_Fades[j].m_flTimeLeft, 0.0f, channel.m_Fades[j].m_flDuration, channel.m_Fades[j].m_flEnd, channel.m_Fades[j].m_flStart );
			channel.m_flValue = MAX( flFade, flCur );

			if ( channel.m_Fades[j].m_flTimeLeft <= 0.0f )
			{
				channel.m_Fades.FastRemove( j );
			}
		}
	}
}
#endif

void ClientModeBlackMesaNormal::Init()
{
	HOOK_MESSAGE( Geiger );

	ListenForGameEvent( "item_pickup" );

	BaseClass::Init();
}

void ClientModeBlackMesaNormal::Shutdown()
{
	BaseClass::Shutdown();
}

void ClientModeBlackMesaNormal::LevelInit( const char *newmap )
{
	BaseClass::LevelInit( newmap );

	for ( int i = BMS_POSTPROCESS_COUNT - 1; i >= 0; i-- )
	{
		m_PostProcess[i].m_Fades.RemoveAll();
		m_PostProcess[i].m_Values.RemoveAll();
	}

	m_flGeigerRange = 1000.0f;
	m_flGeigerRangeCurrent = 1000.0f;

	if ( !m_hMedkitCC )
	{
		m_hMedkitCC = g_pColorCorrectionMgr->AddColorCorrection( "materials/colorcorrection/medkit.raw" );
		m_MedkitCCInterp.Init( 0.0f, 0.0f, 0.0f );
	}

	if ( !m_hBatteryCC )
	{
		m_hBatteryCC = g_pColorCorrectionMgr->AddColorCorrection( "materials/colorcorrection/battery.raw" );
		m_BatteryCCInterp.Init( 0.0f, 0.0f, 0.0f );
	}
}

void ClientModeBlackMesaNormal::LevelShutdown( void )
{
	BaseClass::LevelShutdown();

	for ( int i = BMS_POSTPROCESS_COUNT - 1; i >= 0; i-- )
	{
		m_PostProcess[i].m_Fades.RemoveAll();
		m_PostProcess[i].m_Values.RemoveAll();
	}

	if ( m_hMedkitCC )
	{
		g_pColorCorrectionMgr->RemoveColorCorrection( m_hMedkitCC );
		m_hMedkitCC = 0;
	}

	if ( m_hBatteryCC )
	{
		g_pColorCorrectionMgr->RemoveColorCorrection( m_hBatteryCC );
		m_hBatteryCC = 0;
	}

	m_BatteryCCInterp.Init( 0.0f, 0.0f, 0.0f );
	m_MedkitCCInterp.Init( 0.0f, 0.0f, 0.0f );
}

void ClientModeBlackMesaNormal::Update()
{
	UpdatePickupFades();
	UpdatePostProcess();

	BaseClass::Update();

	C_BlackMesaPlayer *pLocalPlayer = C_BlackMesaPlayer::GetLocalBlackMesaPlayer();

	// Pick the Steam Controller action set from the visible UI
	if ( ::input->IsSteamControllerActive() )
	{
		bool bNeedMenu = false;
		bool bNeedHUD = false;
		bool bNeedSpectator = false;

		m_pViewport->ForEachPanel( [&]( IViewPortPanel *pPanel ) {
			if ( pPanel && pPanel->IsVisible() )
			{
				auto actionset = pPanel->GetPreferredActionSet();
				if ( actionset == GAME_ACTION_SET_MENUCONTROLS )
				{
					bNeedMenu = true;
				}
				else if ( actionset == GAME_ACTION_SET_IN_GAME_HUD )
				{
					bNeedHUD = true;
				}
				else if ( actionset == GAME_ACTION_SET_SPECTATOR )
				{
					bNeedSpectator = true;
				}
			}
		} );

		gHUD.ForEachHudElement( [&]( CHudElement *pElement ) {
			if ( pElement && pElement->IsActive() )
			{
				auto actionset = pElement->GetPreferredActionSet();
				if ( actionset == GAME_ACTION_SET_MENUCONTROLS )
				{
					bNeedMenu = true;
				}
				else if ( actionset == GAME_ACTION_SET_IN_GAME_HUD )
				{
					bNeedHUD = true;
				}
				else if ( actionset == GAME_ACTION_SET_SPECTATOR )
				{
					bNeedSpectator = true;
				}
			}
		} );

		if ( !engine->IsInGame() || !engine->IsConnected() || enginevgui->IsGameUIVisible() || bNeedMenu )
		{
			::input->SetPreferredGameActionSet( GAME_ACTION_SET_MENUCONTROLS );
		}
		else if ( bNeedHUD )
		{
			::input->SetPreferredGameActionSet( GAME_ACTION_SET_IN_GAME_HUD );
		}
		else if ( bNeedSpectator || ( pLocalPlayer && pLocalPlayer->GetTeamNumber() == TEAM_SPECTATOR ) )
		{
			::input->SetPreferredGameActionSet( GAME_ACTION_SET_SPECTATOR );
		}
		else
		{
			::input->SetPreferredGameActionSet( GAME_ACTION_SET_FPSCONTROLS );
		}

		::input->SetGameActionSetFlags( GAME_ACTION_SET_FLAGS_NONE );
	}

	if ( !engine->IsInGame() )
	{
		g_pClientMode->GetViewportAnimationController()->UpdateAnimations( gpGlobals->curtime );
	}
}

void ClientModeBlackMesaNormal::OverrideView( CViewSetup *pSetup )
{
	BaseClass::OverrideView( pSetup );
}

bool ClientModeBlackMesaNormal::CreateMove( float flInputSampleTime, CUserCmd *cmd )
{
	if ( !BaseClass::CreateMove( flInputSampleTime, cmd ) )
		return false;

	return true;
}

bool ClientModeBlackMesaNormal::ShouldDrawCrosshair( void )
{
	return BaseClass::ShouldDrawCrosshair();
}

bool ClientModeBlackMesaNormal::ShouldDrawFog( void )
{
	return BaseClass::ShouldDrawFog();
}

void ClientModeBlackMesaNormal::FireGameEvent( IGameEvent *event )
{
	const char *eventname = event->GetName();
	if ( FStrEq( eventname, "item_pickup" ) )
	{
		int iUserID = event->GetInt( "userid", -1 );
		int iItemID = event->GetInt( "itemid", -1 );
		C_BasePlayer *pPlayer = ToBasePlayer( UTIL_PlayerByUserId( iUserID ) );
		if ( pPlayer && pPlayer == GetLocalOrObservedPlayer() )
		{
			if ( iItemID == 22 || iItemID == 26 )
			{
				m_MedkitCCInterp.Init( 1.0f, 0.0f, 0.5f, INTERP_SPLINE );
			}
			else if ( iItemID == 23 )
			{
				m_BatteryCCInterp.Init( 1.0f, 0.0f, 0.5f, INTERP_SPLINE );
			}
		}
	}

	BaseClass::FireGameEvent( event );
}

void ClientModeBlackMesaNormal::ProcessInput( bool bActive )
{
	BaseClass::ProcessInput( bActive );
}

int ClientModeBlackMesaNormal::KeyInput( int down, ButtonCode_t keynum, const char *pszCurrentBinding )
{
	if ( down && ( keynum == MOUSE_WHEEL_UP || keynum == MOUSE_WHEEL_DOWN ) && gViewPortInterface )
	{
		CBlackMesaScoreboardDialog *pScoreboard = dynamic_cast< CBlackMesaScoreboardDialog * >( gViewPortInterface->FindPanelByName( PANEL_SCOREBOARD ) );
		if ( pScoreboard && pScoreboard->OnMouseWheel( keynum == MOUSE_WHEEL_UP ? 1 : -1 ) )
			return 0;
	}

	return BaseClass::KeyInput( down, keynum, pszCurrentBinding );
}

int ClientModeBlackMesaNormal::HandleSpectatorKeyInput( int down, ButtonCode_t keynum, const char *pszCurrentBinding )
{
	return BaseClass::HandleSpectatorKeyInput( down, keynum, pszCurrentBinding );
}

void ClientModeBlackMesaNormal::VGui_Shutdown()
{
	BaseClass::VGui_Shutdown();
}

void ClientModeBlackMesaNormal::ActivateInGameVGuiContext( vgui::Panel *pPanel )
{
	if ( !pPanel )
		return;

	BaseClass::ActivateInGameVGuiContext( pPanel );

	if ( pPanel->IsMouseInputEnabled() )
	{
		vgui::input()->SetMouseCapture( pPanel->GetVPanel() );
		vgui::input()->SetMouseFocus( pPanel->GetVPanel() );
	}
}

class CBlackMesaModeManager : public IVModeManager
{
public:
	CBlackMesaModeManager() {}
	~CBlackMesaModeManager() {}

	virtual void	Init( void )
	{
		g_pClientMode = GetClientModeNormal();
		PanelMetaClassMgr()->LoadMetaClassDefinitionFile( SCREEN_FILE );
	}

	virtual void	SwitchMode( bool commander, bool force )
	{
	}

	virtual void	LevelInit( const char *newmap )
	{
		g_pClientMode->LevelInit( newmap );

		if ( g_nKillCamMode > OBS_MODE_NONE )
		{
			g_bForceCLPredictOff = false;
		}
		g_nKillCamMode = OBS_MODE_NONE;
	}

	virtual void	LevelShutdown( void )
	{
		g_pClientMode->LevelShutdown();
	}
};

#if defined( BMS_WIN32 ) && defined( CLIENT_DLL ) && defined( _M_IX86 )
static CBlackMesaModeManager g_BlackMesaModeManager;
IVModeManager *modemanager = &g_BlackMesaModeManager;
#else
static CBlackMesaModeManager g_HLModeManager;
IVModeManager *modemanager = &g_HLModeManager;
#endif
