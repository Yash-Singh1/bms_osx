//========= Copyright Crowbar Collective, All rights reserved. ============//
//
// Purpose: GameUI011 for the engine; forwards everything to BlackMesaUI's
//			ProxyExternalUI interface.
//
//=============================================================================//

#include "cbase.h"
#ifdef WIN32
#undef _snprintf
extern "C" int __cdecl _snprintf( char *, size_t, const char *, ... );
#endif
#include "bms_proxyui.h"
#include "tier0/icommandline.h"
#include "tier2/tier2.h"
#include "tier3/tier3.h"
#include "filesystem.h"
#include "inputsystem/iinputsystem.h"
#include "ienginevgui.h"
#include "engine/IEngineSound.h"
#include "vgui/ILocalize.h"
#include "vgui/ISurface.h"
#include "vgui/IPanel.h"
#include "vgui/IVGui.h"
#include "vgui/IInput.h"
#include "vgui_controls/AnimationController.h"
#include "clientsteamcontext.h"

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

static ProxyGameUI g_ProxyGameUI;
EXPOSE_SINGLE_INTERFACE_GLOBALVAR( ProxyGameUI, IGameUI, GAMEUI_INTERFACE_VERSION, g_ProxyGameUI );

void ProxyGameUI::Print( const char *pMessage )
{
	IProxyExternalUI *pExternalUI = m_pData->m_pExternalUI;
	if ( pExternalUI )
		pExternalUI->onGameConsoleMessage( pMessage );
}

void ProxyGameUI::DPrint( const char *pMessage )
{
	IProxyExternalUI *pExternalUI = m_pData->m_pExternalUI;
	if ( pExternalUI )
		pExternalUI->onGameConsoleDeveloperMessage( pMessage );
}

void ProxyGameUI::RefreshComplete( HServerListRequest hRequest, EMatchMakingServerResponse response )
{
	IProxyExternalUI *pExternalUI = m_pData->m_pExternalUI;
	m_pData->m_pSteamMatchmakingServers->ReleaseRequest( hRequest );
	if ( pExternalUI )
		pExternalUI->onMatchmakingQueryCompleted( hRequest );
}

void ProxyGameUI::ColorPrint( const Color &clr, const char *pMessage )
{
	if ( m_pData->m_pExternalUI )
	{
		Vector color( clr.r() / 255.0f, clr.g() / 255.0f, clr.b() / 255.0f );
		m_pData->m_pExternalUI->onGameConsoleColoredMessage( *(ProxyUIVector3D *)&color, clr.a() / 255.0f, pMessage );
	}
}

void ProxyGameUI::PostInit()
{
	m_pData->m_pCvar->InstallConsoleDisplayFunc( this );
}

void ProxyGameUI::Connect( CreateInterfaceFn gameFactory )
{
}

void ProxyGameUI::Start()
{
}

void ProxyGameUI::OnGameUIActivated()
{
	m_pData->m_pExternalUI->onGameUIActiaved();
}

void ProxyGameUI::OLD_OnConnectToServer( const char *game, int IP, int port )
{
}

void ProxyGameUI::OnDisconnectFromServer_OLD( uint8 eSteamLoginFailure, const char *username )
{
}

bool ProxyGameUI::UpdateProgressBar( float progress, const char *statusText )
{
	m_pData->m_pExternalUI->onUpdateProgressValue( progress, statusText );
	return m_pData->m_bShouldUpdateProgressBar;
}

bool ProxyGameUI::SetShowProgressText( bool show )
{
	return false;
}

void ProxyGameUI::ShowNewGameDialog( int chapter )
{
}

void ProxyGameUI::SessionNotification( const int notification, const int param )
{
}

void ProxyGameUI::SystemNotification( const int notification )
{
}

void ProxyGameUI::ShowMessageDialog( const uint nType, vgui::Panel *pOwner )
{
}

void ProxyGameUI::UpdatePlayerInfo( uint64 nPlayerId, const char *pName, int nTeam, byte cVoiceState, int nPlayersNeeded, bool bHost )
{
}

void ProxyGameUI::SessionSearchResult( int searchIdx, void *pHostData, XSESSION_SEARCHRESULT *pResult, int ping )
{
}

void ProxyGameUI::OnCreditsFinished( void )
{
}

void ProxyGameUI::SetLoadingBackgroundDialog( vgui::VPANEL panel )
{
}

void ProxyGameUI::BonusMapUnlock( const char *pchFileName, const char *pchMapName )
{
}

void ProxyGameUI::BonusMapComplete( const char *pchFileName, const char *pchMapName )
{
}

void ProxyGameUI::BonusMapChallengeUpdate( const char *pchFileName, const char *pchMapName, const char *pchChallengeName, int iBest )
{
}

void ProxyGameUI::BonusMapChallengeNames( char *pchFileName, char *pchMapName, char *pchChallengeName )
{
}

void ProxyGameUI::BonusMapChallengeObjectives( int &iBronze, int &iSilver, int &iGold )
{
}

void ProxyGameUI::BonusMapDatabaseSave( void )
{
}

int ProxyGameUI::BonusMapNumAdvancedCompleted( void )
{
	return 0;
}

void ProxyGameUI::BonusMapNumMedals( int piNumMedals[ 3 ] )
{
}

bool ProxyGameUI::ValidateStorageDevice( int *pStorageDeviceValidated )
{
	return false;
}

void ProxyGameUI::SetProgressOnStart()
{
}

void ProxyGameUI::OnConfirmQuit( void )
{
}

void ProxyGameUI::SetMainMenuOverride( vgui::VPANEL panel )
{
}

void ProxyGameUI::SendMainMenuCommand( const char *pszCommand )
{
}

#ifdef _MSC_VER
static FORCEINLINE void RunCommand( ICvar *pCvar, const char *pszCommand )
#else
static void RunCommand( ICvar *pCvar, const char *pszCommand )
#endif
{
	ConCommand *pCommand = pCvar->FindCommand( pszCommand );
	if ( !pCommand )
		return;

	CCommand args;
	args.Tokenize( pszCommand );
	pCommand->Dispatch( args );
}

void ProxyGameUI::OnLevelLoadingFinished( bool bError, const char *failureReason, const char *extendedReason )
{
	m_pData->m_bLevelLoading = false;

	IVEngineClient *pEngine = m_pData->m_pEngine;
	if ( !bError && m_pData->m_pEngineVGui->IsGameUIVisible() && pEngine->GetMaxClients() > 1 && !pEngine->IsLevelMainMenuBackground() )
	{
		RunCommand( m_pData->m_pCvar, "gameui_preventescape" );
		m_pData->m_bLevelLoadingFinishedPending = true;
		m_pData->m_flLevelLoadingFinishedTime = (float)Plat_FloatTime() + 0.5f;
		return;
	}

	m_pData->m_pExternalUI->onLevelLoadingFinished( bError, failureReason, extendedReason );
}

bool ProxyGameUI::IsMainMenuVisible( void )
{
	return GetProxyUIRootPanel()->IsVisible();
}

bool ProxyGameUI::HandlesEscape() const
{
	return m_pData && m_pData->m_pExternalUI && m_pData->m_bHandlesEscape &&
		m_pData->m_pEngineVGui->IsGameUIVisible();
}

void ProxyGameUI::Initialize( CreateInterfaceFn appFactory )
{
	ConnectTier1Libraries( &appFactory, 1 );
	ConnectTier2Libraries( &appFactory, 1 );
	ConVar_Register( FCVAR_CLIENTDLL );
	ConnectTier3Libraries( &appFactory, 1 );

	float flTime = Plat_FloatTime();
	m_pData->m_flLastFrameTime = flTime;

	ICvar *pCvar = (ICvar *)appFactory( CVAR_INTERFACE_VERSION, NULL );
	IVEngineClient *pEngine = (IVEngineClient *)appFactory( VENGINE_CLIENT_INTERFACE_VERSION, NULL );
	IEngineSound *pEngineSound = (IEngineSound *)appFactory( IENGINESOUND_CLIENT_INTERFACE_VERSION, NULL );
	IInputSystem *pInputSystem = (IInputSystem *)appFactory( INPUTSYSTEM_INTERFACE_VERSION, NULL );
	IFileSystem *pFileSystem = (IFileSystem *)appFactory( FILESYSTEM_INTERFACE_VERSION, NULL );
	ILocalize *pLocalize = (ILocalize *)appFactory( LOCALIZE_INTERFACE_VERSION, NULL );
	IEngineVGui *pEngineVGui = (IEngineVGui *)appFactory( VENGINE_VGUI_VERSION, NULL );
	vgui::IVGui *pVGui = (vgui::IVGui *)appFactory( VGUI_IVGUI_INTERFACE_VERSION, NULL );
	vgui::ISurface *pSurface = (vgui::ISurface *)appFactory( VGUI_SURFACE_INTERFACE_VERSION, NULL );
	vgui::IPanel *pPanel = (vgui::IPanel *)appFactory( VGUI_PANEL_INTERFACE_VERSION, NULL );
	vgui::IInput *pInput = (vgui::IInput *)appFactory( VGUI_INPUT_INTERFACE_VERSION, NULL );
	ISteamFriends *pSteamFriends = ClientSteamContext().SteamFriends();
	ISteamMatchmakingServers *pSteamMatchmakingServers = ClientSteamContext().SteamMatchmakingServers();
	ISteamUtils *pSteamUtils = ClientSteamContext().SteamUtils();
	IAchievementMgr *pAchievementMgr = pEngine->GetAchievementMgr();

	m_pData->m_pCvar = pCvar;
	m_pData->m_pEngine = pEngine;
	m_pData->m_pEngineSound = pEngineSound;
	m_pData->m_pInputSystem = pInputSystem;
	m_pData->m_pFileSystem = pFileSystem;
	m_pData->m_pLocalize = pLocalize;
	m_pData->m_pEngineVGui = pEngineVGui;
	m_pData->m_pVGui = pVGui;
	m_pData->m_pSurface = pSurface;
	m_pData->m_pPanel = pPanel;
	m_pData->m_pInput = pInput;
	m_pData->m_pSteamFriends = pSteamFriends;
	m_pData->m_pSteamMatchmakingServers = pSteamMatchmakingServers;
	m_pData->m_pSteamUtils = pSteamUtils;
	m_pData->m_pAchievementMgr = pAchievementMgr;

	pLocalize->AddFile( "resource/gameui_%language%.txt", "GAME", true );
	pLocalize->AddFile( "resource/bms_%language%.txt", "GAME", true );
	pLocalize->AddFile( "resource/crowbarcollective_%language%.txt", "GAME", true );
	pLocalize->AddFile( "resource/valve_%language%.txt", "GAME", true );

	// The December menu routes Escape through the same back action as B.
	// Earlier menus ignore Escape and rely on the engine to close them.
	CUtlBuffer utils;
	if ( pFileSystem->ReadFile( "ui/themes/default/utils.qml", "GAME", utils ) )
	{
		utils.PutChar( 0 );
		m_pData->m_bHandlesEscape = V_strstr( (const char *)utils.Base(), "function processBack()" ) != NULL;
	}

	m_pData->m_pExternalUIModule = Sys_LoadModule( "BlackMesaUI" );
	m_pData->m_ExternalUIFactory = Sys_GetFactory( m_pData->m_pExternalUIModule );
	m_pData->m_pExternalUI = (IProxyExternalUI *)m_pData->m_ExternalUIFactory( "ProxyExternalUI", NULL );

	int argc = CommandLine()->ParmCount();
	const char **argv = new const char *[ argc ];
	for ( int i = 0; i < argc; ++i )
	{
		argv[ i ] = CommandLine()->GetParm( i );
	}
	IProxyUIEngineClient *pEngineClient = GetProxyUIEngineClient();
	m_pData->m_pExternalUI->initialize( pEngineClient, argc, argv );
	delete[] argv;

	vgui::VPANEL parent = pEngineVGui->GetPanel( PANEL_GAMEUIDLL );
	ProxyUIRootPanel *pRootPanel = GetProxyUIRootPanel();
	pRootPanel->SetParent( parent );
	pRootPanel->SetExternalUI( m_pData->m_pExternalUI );
}

void ProxyGameUI::Shutdown()
{
	m_pData->m_pCvar->RemoveConsoleDisplayFunc( this );
	m_pData->m_pExternalUI->shutdown();
	m_pData->m_pExternalUI = NULL;

	ConVar_Unregister();
	DisconnectTier3Libraries();
	DisconnectTier2Libraries();
	DisconnectTier1Libraries();
}

void ProxyGameUI::OnGameUIHidden()
{
	GetProxyUIRootPanel()->HideCharacterPreview();
	m_pData->m_pExternalUI->onGameUIHidden();
}

void ProxyGameUI::OnLevelLoadingStarted( const char *levelName, bool bLocalServer, bool bShowProgressDialog )
{
	GetProxyUIRootPanel()->HideCharacterPreview();
	m_pData->m_bLevelLoading = true;
	m_pData->m_bTeamSelectionRequested = false;
	if ( m_pData->m_bLevelLoadingFinishedPending )
	{
		m_pData->m_bLevelLoadingFinishedPending = false;
		RunCommand( m_pData->m_pCvar, "gameui_allowescape" );
	}
	m_pData->m_pExternalUI->onLevelLoadingStarted( levelName, bLocalServer, bShowProgressDialog );
}

void ProxyGameUI::OnConnectToServer2( const char *game, int IP, int connectionPort, int queryPort )
{
	ProxyUI_OnConnectToServer( IP, connectionPort, queryPort );
}

void ProxyGameUI::OnDisconnectFromServer( uint8 eSteamLoginFailure )
{
	m_pData->m_bTeamSelectionRequested = false;
	ProxyUI_OnDisconnectFromServer();
	if ( m_pData->m_bLevelLoadingFinishedPending )
	{
		m_pData->m_bLevelLoadingFinishedPending = false;
		RunCommand( m_pData->m_pCvar, "gameui_allowescape" );
		m_pData->m_pExternalUI->onLevelLoadingFinished( false, "", "" );
	}
	m_pData->m_pExternalUI->onDisconnectedFromServer();
}

//-----------------------------------------------------------------------------
// Purpose: copies printable UTF-8 into a 128-byte buffer, dropping control
//			characters, invalid sequences and the bidi/zero-width marks below,
//			skipping leading and trimming trailing whitespace
//-----------------------------------------------------------------------------
static const char * const s_pszStrippedSequences[] =
{
	"\xE2\x80\x8B",	// zero width space
	"\xE2\x80\xAE",	// right-to-left override
	"\xE2\x80\x8E",	// left-to-right mark
	"\xE2\x80\x8F",	// right-to-left mark
	"\xE2\x80\xAA",	// left-to-right embedding
	"\xE2\x80\xAB",	// right-to-left embedding
	"\xE2\x80\xAC",	// pop directional formatting
	"\xE2\x81\xA6",	// left-to-right isolate
	"\xE2\x81\xA7",	// right-to-left isolate
	"\xE2\x81\xA9",	// pop directional isolate
	NULL
};

static bool IsStrippedSequence( const char *pIn, size_t *pOutLen )
{
	if ( !pIn || !pOutLen )
		return false;

	*pOutLen = 0;

	if ( !pIn[0] || !pIn[1] || !pIn[2] )
		return false;

	for ( int i = 0; s_pszStrippedSequences[i]; ++i )
	{
		if ( !V_memcmp( pIn, s_pszStrippedSequences[i], 3 ) )
		{
			*pOutLen = 3;
			return true;
		}
	}

	return false;
}

static bool GetUtf8CharLength( unsigned char ch, size_t *pOutLen )
{
	if ( !pOutLen )
		return false;

	if ( ch < 0x80 )
	{
		*pOutLen = 1;
		return true;
	}
	if ( ( ch & 0xE0 ) == 0xC0 )
	{
		*pOutLen = 2;
		return true;
	}
	if ( ( ch & 0xF0 ) == 0xE0 )
	{
		*pOutLen = 3;
		return true;
	}
	if ( ( ch & 0xF8 ) == 0xF0 )
	{
		*pOutLen = 4;
		return true;
	}

	return false;
}

static void CopySanitizedString( const char *pIn, char *pOut, size_t nOutSize )
{
	if ( !pIn || !pOut || !nOutSize )
		return;

	size_t nMax = nOutSize - 1;
	bool bStarted = false;
	char *pDest = pOut;
	size_t nLen = 0;

	while ( *pIn )
	{
		if ( nLen >= nMax )
			break;

		size_t nSeqLen = 0;
		if ( IsStrippedSequence( pIn, &nSeqLen ) )
		{
			pIn += nSeqLen;
			continue;
		}

		unsigned char c = (unsigned char)*pIn;
		nSeqLen = 0;
		if ( !GetUtf8CharLength( c, &nSeqLen ) )
		{
			++pIn;
			continue;
		}

		if ( nSeqLen > nMax - nLen )
		{
			++pIn;
			continue;
		}

		if ( nSeqLen == 1 )
		{
			if ( c < 0x20 && c != '\n' && c != '\t' )
			{
				++pIn;
				continue;
			}

			if ( !bStarted && ( c == ' ' || c == '\n' || c == '\t' ) )
			{
				++pIn;
				continue;
			}
		}
		else
		{
			bool bValid = true;
			for ( size_t i = 1; i < nSeqLen; ++i )
			{
				if ( ( (unsigned char)pIn[i] & 0xC0 ) != 0x80 )
				{
					bValid = false;
					break;
				}
			}
			if ( !bValid )
			{
				++pIn;
				continue;
			}
		}

		for ( size_t i = 0; i < nSeqLen && nLen < nMax; ++i )
		{
			*pDest++ = *pIn++;
			++nLen;
		}
		bStarted = true;
	}

	*pDest = 0;
	while ( nLen > 0 )
	{
		char ch = pOut[nLen - 1];
		if ( ch != ' ' && ch != '\n' && ch != '\t' )
			break;
		--nLen;
		pOut[nLen] = 0;
	}
}

ProxyGameUI::~ProxyGameUI()
{
	delete m_pData;
}

CON_COMMAND( ui_leaveserver, "Disconnects, resets maxplayers to 1 once the local server has shut down, then runs the given commands (one quoted argument)." )
{
	BMSGameUI()->LeaveServer( args.Arg( 1 ) );
}

#ifdef _MSC_VER
static NOINLINE void FinishDeferredLevelLoading( ProxyGameUIData *pData, bool bShowTeamSelection )
#else
static inline void FinishDeferredLevelLoading( ProxyGameUIData *pData, bool bShowTeamSelection )
#endif
{
	pData->m_bLevelLoadingFinishedPending = false;
	RunCommand( pData->m_pCvar, "gameui_allowescape" );
	if ( bShowTeamSelection )
	{
		ProxyUIMessage message( "teamSelectionRequested" );
		ProxyUI_SendMessage( message );
	}
	pData->m_pExternalUI->onLevelLoadingFinished( false, "", "" );
	if ( !bShowTeamSelection )
		RunCommand( pData->m_pCvar, "gameui_hide" );
}

#ifdef _MSC_VER
void SendTeamSelectionRequested()
#else
static inline void SendTeamSelectionRequested()
#endif
{
	ProxyUIMessage message( "teamSelectionRequested" );
	ProxyUI_SendMessage( message );
}

void ProxyGameUI::RunFrame()
{
	IEngineVGui *pEngineVGui = m_pData->m_pEngineVGui;
	vgui::ISurface *pSurface = m_pData->m_pSurface;
	vgui::IPanel *pPanel = m_pData->m_pPanel;

	float flTime = Plat_FloatTime();
	float flFrameTime = MAX( 0.0f, flTime - m_pData->m_flLastFrameTime );
	m_pData->m_flLastFrameTime = flTime;

	int wide, tall;
	pSurface->GetScreenSize( wide, tall );

	ProxyUIRootPanel *pRootPanel = GetProxyUIRootPanel();
	pRootPanel->SetSize( wide, tall );
	pRootPanel->SetPaintBackgroundEnabled( false );
	pRootPanel->SetPaintEnabled( true );
	pRootPanel->SetVisible( true );
	pRootPanel->SetZPos( 1 );
	pRootPanel->Update( flFrameTime );

	vgui::VPANEL gameUIPanel = pEngineVGui->GetPanel( PANEL_GAMEUIDLL );
	pPanel->SetVisible( gameUIPanel, m_pData->m_bRootPanelVisible );

	vgui::GetAnimationController()->UpdateAnimations( flTime );

	if ( m_pData->m_nLeaveServerFrames > 0 && !m_pData->m_pEngine->IsDrawingLoadingImage() )
	{
		if ( --m_pData->m_nLeaveServerFrames == 0 )
		{
			CUtlString command( "maxplayers 1\n" );
			command += m_pData->m_LeaveServerCommands;
			command += "\n";
			m_pData->m_LeaveServerCommands.Clear();
			m_pData->m_pEngine->ClientCmd_Unrestricted( command.Get() );
		}
	}

	ProxyUI_SendTeamState();
	ProxyUI_UpdateServerHistory();
	ProxyUI_UpdateControllerBindings();

	if ( m_pData->m_bLevelLoadingFinishedPending )
	{
#ifdef _MSC_VER
		if ( m_pData->m_bTeamSelectionRequested )
		{
			m_pData->m_bTeamSelectionRequested = false;
			FinishDeferredLevelLoading( m_pData, true );
		}
		else if ( flTime >= m_pData->m_flLevelLoadingFinishedTime )
		{
			FinishDeferredLevelLoading( m_pData, false );
		}
#else
		if ( !m_pData->m_bTeamSelectionRequested )
		{
			if ( flTime < m_pData->m_flLevelLoadingFinishedTime )
				return;
			FinishDeferredLevelLoading( m_pData, false );
		}
		else
		{
			m_pData->m_bTeamSelectionRequested = false;
			FinishDeferredLevelLoading( m_pData, true );
		}
#endif
	}

	ProxyGameUIData *pData = m_pData;
	IProxyExternalUI *pExternalUI = pData->m_pExternalUI;
	IVEngineClient *pEngine = pData->m_pEngine;
	if ( pData->m_bTeamSelectionRequested && !pData->m_bLevelLoading && pEngine->IsInGame() )
	{
		m_pData->m_bTeamSelectionRequested = false;
		if ( pExternalUI && GetProxyUIEngineClient()->IsInMultiplayerMode() )
		{
			SendTeamSelectionRequested();
			if ( !pEngineVGui->IsGameUIVisible() )
				pEngine->ClientCmd_Unrestricted( "gameui_activate" );
		}
	}
}

ProxyGameUI *BMSGameUI()
{
	return &g_ProxyGameUI;
}

ProxyGameUIData::ProxyGameUIData( ProxyGameUI *pOwner ) :
	m_pOwner( pOwner ),
	m_flLastFrameTime( 0.0f ),
	m_bShouldUpdateProgressBar( false ),
	m_bRootPanelVisible( true ),
	m_bHandlesEscape( false ),
	m_bLevelLoading( false ),
	m_bTeamSelectionRequested( false ),
	m_bLevelLoadingFinishedPending( false ),
	m_flLevelLoadingFinishedTime( 0.0f ),
	m_nLeaveServerFrames( 0 ),
	m_pCvar( NULL ),
	m_pEngine( NULL ),
	m_pEngineSound( NULL ),
	m_pInputSystem( NULL ),
	m_pFileSystem( NULL ),
	m_pLocalize( NULL ),
	m_pEngineVGui( NULL ),
	m_pVGui( NULL ),
	m_pSurface( NULL ),
	m_pPanel( NULL ),
	m_pInput( NULL ),
	m_pSteamFriends( NULL ),
	m_pSteamMatchmakingServers( NULL ),
	m_pSteamUtils( NULL ),
	m_pAchievementMgr( NULL ),
	m_pExternalUI( NULL ),
	m_pExternalUIModule( NULL ),
	m_ExternalUIFactory( NULL ),
	m_AmbientSounds( 16, 256 )
{
}

ProxyGameUI::ProxyGameUI()
{
	m_pData = new ProxyGameUIData( this );
}

ICvar *ProxyGameUI::GetCvar() { return m_pData->m_pCvar; }
IVEngineClient *ProxyGameUI::GetEngine() { return m_pData->m_pEngine; }
IEngineSound *ProxyGameUI::GetEngineSound() { return m_pData->m_pEngineSound; }
IInputSystem *ProxyGameUI::GetInputSystem() { return m_pData->m_pInputSystem; }
IFileSystem *ProxyGameUI::GetFileSystem() { return m_pData->m_pFileSystem; }
ILocalize *ProxyGameUI::GetLocalize() { return m_pData->m_pLocalize; }
IEngineVGui *ProxyGameUI::GetEngineVGui() { return m_pData->m_pEngineVGui; }
vgui::IVGui *ProxyGameUI::GetVGui() { return m_pData->m_pVGui; }
vgui::ISurface *ProxyGameUI::GetSurface() { return m_pData->m_pSurface; }
vgui::IPanel *ProxyGameUI::GetPanel() { return m_pData->m_pPanel; }
vgui::IInput *ProxyGameUI::GetInput() { return m_pData->m_pInput; }
ISteamFriends *ProxyGameUI::GetSteamFriends() { return m_pData->m_pSteamFriends; }
ISteamMatchmakingServers *ProxyGameUI::GetSteamMatchmakingServers() { return m_pData->m_pSteamMatchmakingServers; }
ISteamUtils *ProxyGameUI::GetSteamUtils() { return m_pData->m_pSteamUtils; }
IAchievementMgr *ProxyGameUI::GetAchievementMgr() { return m_pData->m_pAchievementMgr; }

bool ProxyGameUI::ShouldUpdateProgressBar()
{
	return m_pData->m_bShouldUpdateProgressBar;
}

void ProxyGameUI::SetShouldUpdateProgressBar( bool bUpdate )
{
	m_pData->m_bShouldUpdateProgressBar = bUpdate;
}

bool ProxyGameUI::GetRootPanelVisibility()
{
	return m_pData->m_bRootPanelVisible;
}

void ProxyGameUI::SetRootPanelVisibility( bool bVisible )
{
	m_pData->m_bRootPanelVisible = bVisible;
}

bool ProxyGameUI::SendMessage( const char *pMessage )
{
	IProxyExternalUI *pExternalUI = m_pData->m_pExternalUI;
	if ( !pExternalUI || !pExternalUI->isInitialized() )
		return false;

	pExternalUI->onMessageReceived( pMessage );
	return true;
}

void ProxyGameUI::ReleaseHeldKeys()
{
	IProxyExternalUI *pExternalUI = m_pData->m_pExternalUI;
	if ( !pExternalUI || !pExternalUI->isInitialized() )
		return;

	pExternalUI->releaseHeldKeys();
}

void ProxyGameUI::ShowConsole()
{
	IProxyExternalUI *pExternalUI = m_pData->m_pExternalUI;
	if ( pExternalUI )
		pExternalUI->onGameConsoleActived();
}

void ProxyGameUI::HideConsole()
{
	IProxyExternalUI *pExternalUI = m_pData->m_pExternalUI;
	if ( pExternalUI )
		pExternalUI->onGameConsoleHidden();
}

void ProxyGameUI::ClearConsole()
{
	IProxyExternalUI *pExternalUI = m_pData->m_pExternalUI;
	if ( pExternalUI )
		pExternalUI->onGameConsoleCleared();
}

void ProxyGameUI::RequestTeamSelection()
{
	m_pData->m_bTeamSelectionRequested = true;
}

void ProxyGameUI::LeaveServer( const char *pszCommands )
{
	if ( m_pData->m_pEngine->IsDrawingLoadingImage() )
	{
		DevMsg( "ui_leaveserver: ignored while a level is loading\n" );
		return;
	}

	RunCommand( m_pData->m_pCvar, "disconnect" );
	m_pData->m_nLeaveServerFrames = 2;
	m_pData->m_LeaveServerCommands = pszCommands ? pszCommands : "";
}

void ProxyGameUI::OnServerResponse( HServerListRequest hRequest, int iServer, bool bResponded )
{
	IProxyExternalUI *pExternalUI = m_pData->m_pExternalUI;
	if ( !pExternalUI )
		return;

	gameserveritem_t *pServer = m_pData->m_pSteamMatchmakingServers->GetServerDetails( hRequest, iServer );
	if ( !pServer )
		return;

	ProxyUIServerEntry entry;
	memset( &entry, 0, sizeof( entry ) );
	CopySanitizedString( pServer->GetName(), entry.name, sizeof( entry.name ) );
	CopySanitizedString( pServer->m_szMap, entry.map, sizeof( entry.map ) );
	CopySanitizedString( pServer->m_szGameDir, entry.gameDirectory, sizeof( entry.gameDirectory ) );
	CopySanitizedString( pServer->m_szGameDescription, entry.gameDescription, sizeof( entry.gameDescription ) );
	CopySanitizedString( pServer->m_NetAdr.GetConnectionAddressString(), entry.connectionAddressString, sizeof( entry.connectionAddressString ) );
	entry.steamApplicationId = pServer->m_nAppID;
	entry.ping = pServer->m_nPing;
	entry.playersOnServerCurrently = pServer->m_nPlayers;
	entry.playersOnServerMaximum = pServer->m_nMaxPlayers;
	entry.botsOnServerCurrently = pServer->m_nBotPlayers;
	entry.isPasswordProtected = pServer->m_bPassword;
	entry.isSecure = pServer->m_bSecure;
	entry.lastPlayed = pServer->m_ulTimeLastPlayed;
	entry.queryPort = pServer->m_NetAdr.GetQueryPort();
	entry.isResponding = bResponded;
	pExternalUI->onMatchmakingServerResponded( entry, hRequest );
}

void ProxyGameUI::ServerResponded( HServerListRequest hRequest, int iServer )
{
	OnServerResponse( hRequest, iServer, true );
}

void ProxyGameUI::ServerFailedToRespond( HServerListRequest hRequest, int iServer )
{
	OnServerResponse( hRequest, iServer, false );
}

static IEngineSound *EngineSound()
{
	return BMSGameUI()->GetEngineSound();
}

bool ProxyGameUI::IsSoundStillPlaying( int nSoundId )
{
	return EngineSound()->IsSoundStillPlaying( nSoundId );
}

void ProxyGameUI::StopSoundById( int nSoundId )
{
	EngineSound()->StopSoundByGuid( nSoundId );
}

void ProxyGameUI::SetVolumeById( int nSoundId, float flVolume )
{
	EngineSound()->SetVolumeByGuid( nSoundId, flVolume );
}

void ProxyGameUI::StopAllAmbientSounds()
{
	for ( int i = m_pData->m_AmbientSounds.Count() - 1; i >= 0; --i )
	{
		StopSoundById( m_pData->m_AmbientSounds[i] );
	}
	m_pData->m_AmbientSounds.RemoveAll();
}

int ProxyGameUI::PlayAmbientSound( const char *pSoundName, float flVolume )
{
	int nSoundId = EngineSound()->EmitAmbientSound( pSoundName, flVolume, PITCH_NORM, 0, 0.0f );
	for ( int i = m_pData->m_AmbientSounds.Count() - 1; i >= 0; --i )
	{
		if ( !IsSoundStillPlaying( m_pData->m_AmbientSounds[i] ) )
			m_pData->m_AmbientSounds.Remove( i );
	}
	m_pData->m_AmbientSounds.AddToTail( nSoundId );
	return nSoundId;
}
