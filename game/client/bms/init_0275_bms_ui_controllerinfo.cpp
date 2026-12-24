//========= Copyright Crowbar Collective, All rights reserved. ============//
//
// Purpose: engine side of the external UI (IProxyUIEngineClient for BlackMesaUI).
//
//=============================================================================//

#include "cbase.h"
#include "bms_proxyui.h"
#include "filesystem.h"
#include "inputsystem/iinputsystem.h"
#include "tier1/ilocalize.h"
#include "vgui/ISurface.h"
#include "gamerules.h"
#include "tier0/icommandline.h"
#include "inetchannelinfo.h"
#include "tier1/utlbuffer.h"
#include "vtf/vtf.h"
#include "bitmap/tgaloader.h"
#include "iachievementmgr.h"
#include "tier1/fmtstr.h"
#include "tier1/convar_serverbounded.h"
#include "tier1/netadr.h"
#include "game/client/iviewport.h"
#include "c_playerresource.h"
#include "CharacterFile.h"
#include <algorithm>

// memdbgon must be the last include file in a .cpp file!!!
#ifdef WIN32
#undef time
#include <time.h>
#define time(x) ((uint32)_time64(x))
#endif
#include "tier0/memdbgon.h"

class ProxyUIEngineClient : public IProxyUIEngineClient
{
public:
	virtual ~ProxyUIEngineClient();

	virtual void ExecuteServerCommand( const char *pCommandString );
	virtual void ExecuteClientCommand( const char *pCommandString );
	virtual void ExecuteClientCommandUnrestricted( const char *pCommandString );
	virtual bool IsInGame();
	virtual bool IsInMultiplayerMode();
	virtual bool IsLevelMainMenuBackground();
	virtual unsigned int CompareExchangeShareableTextureLock( unsigned int nExchange, unsigned int nComparand );
	virtual unsigned int LoadShareableTextureLock();
	virtual void WriteHostMultiplayerSettings();
	virtual void GetAvailableMultiplayerModels( int *pCount, ProxyUIMultiplayerModel *pModels );
	virtual void GetCurrentMultiplayerModel( ProxyUIMultiplayerModel *pModel );
	virtual int GetMultiplayerModelSkins( const char *pModel );
	virtual void SetCurrentMultiplayerModel( const char *pModel, int nSkin );
	virtual int GetMaxClients();
	virtual const char *GetGameDirectory();
	virtual void GetChapterName( char *pBuffer, int nBufferSize );
	virtual void GetMainMenuBackgroundName( char *pBuffer, int nBufferSize );
	virtual const char *GetLevelName();
	virtual const char *GetLevelNameShort();
	virtual int GetLevelVersion();
	virtual const char *KeyLookupBinding( const char *pBinding );
	virtual void KeyLookupBindingList( const char *pBinding, char *pBuffer, int nBufferSize );
	virtual const char *KeyLookupBindingExact( const char *pBinding );
	virtual void KeyLookupBindingListExact( const char *pBinding, char *pBuffer, int nBufferSize );
	virtual const char *KeyBindingForKey( int nButtonCode );
	virtual const char *KeyButtonCodeToString( int nButtonCode );
	virtual int KeyButtonStringToCode( const char *pButtonString );
	virtual void RequestKeyCapture();
	virtual int GetEngineBuildNumber();
	virtual const char *GetProductVersionString();
	virtual int GetClientVersion();
	virtual bool IsWindowedMode();
	virtual bool IsWindowedBorderlessMode();
	virtual void ListVideoModes( int *pCount, ProxyUIVideoModeDescription *pModes );
	virtual void PlaySoundEffect( const char *pSoundName );
	virtual int PlayAmbientSound( const char *pSoundName, float flVolume );
	virtual bool IsSoundStillPlaying( int nSoundId );
	virtual void StopSoundById( int nSoundId );
	virtual void SetVolumeById( int nSoundId, float flVolume );
	virtual void StopAllAmbientSounds();
	virtual const char *GetLocalizedString( const char *pStringId );
	virtual int ReadFile( void *pOutput, int nSize, void *hFile );
	virtual int WriteFile( const void *pInput, int nSize, void *hFile );
	virtual void *OpenFile( const char *pFileName, const char *pOptions, const char *pPathID );
	virtual void CloseFile( void *hFile );
	virtual void SeekFile( void *hFile, int nPosition, int nSeekType );
	virtual unsigned int TellFile( void *hFile );
	virtual unsigned int SizeFile( void *hFile );
	virtual void FlushFile( void *hFile );
	virtual bool IsDirectory( const char *pFileName, const char *pPathID );
	virtual void ListDirectoryEntries( const char *pWildCard, char *pBuffer, int nBufferSize, const char *pPathID );
	virtual float GetConsoleVariableAsFloat( const char *pName );
	virtual int GetConsoleVariableAsInt( const char *pName );
	virtual bool GetConsoleVariableAsBoolean( const char *pName );
	virtual ProxyUIVector3D GetConsoleVariableAsVector( const char *pName );
	virtual const char *GetConsoleVariableAsString( const char *pName );
	virtual void SetConsoleVariableAsFloat( const char *pName, float flValue );
	virtual void SetConsoleVariableAsInt( const char *pName, int nValue );
	virtual void SetConsoleVariableAsBoolean( const char *pName, bool bValue );
	virtual void SetConsoleVariableAsVector( const char *pName, const ProxyUIVector3D &value );
	virtual void SetConsoleVariableAsString( const char *pName, const char *pValue );
	virtual void ListConsoleAutocompleteEntries( const char *pPartialCommand, char *pBuffer, int nBufferSize );
	virtual void ListConsoleSuggestions( const char *pCommand, const char *pPartialArgument, char *pBuffer, int nBufferSize );
	virtual void LoadVTFImage( const char *pFileName, int *pWidth, int *pHeight, unsigned char *pData );
	virtual void LoadTGAImage( const char *pFileName, int *pWidth, int *pHeight, unsigned char *pData );
	virtual void GrabInputForGameUI();
	virtual void ReleaseInputFromGameUI();
	virtual bool ShouldUpdateProgressBar();
	virtual void SetShouldUpdateProgressBar( bool bUpdate );
	virtual bool GetRootPanelVisibility();
	virtual void SetRootPanelVisibility( bool bVisible );
	virtual void ListSaveEntries( int *pCount, ProxyUISaveEntry *pEntries );
	virtual bool RemoveSaveEntry( const char *pSaveEntryName );
	virtual void ActivateSteamOverlay( const char *pDialogName );
	virtual void ActivateSteamOverlayToWebPage( const char *pURL );
	virtual void MatchmakingCancelQuery( void *hQuery );
	virtual void *RequestFavoritesServerList();
	virtual void *RequestFriendsServerList();
	virtual void *RequestHistoryServerList();
	virtual void *RequestInternetServerList();
	virtual void *RequestLANServerList();
	virtual void *RequestSpectatorServerList();
	virtual int GetSteamApplicationId();
	virtual void ListAchievementEntries( int *pCount, ProxyUIAchievementEntry *pEntries );
	virtual const char *GetControllerType();
	virtual void ListDlcEntries( int *pCount, ProxyUIDlcEntry *pEntries );
	virtual void ShowCharacterPreview( const char *pModel, int nSkin, float flYaw, int x, int y, int w, int h );
	virtual void HideCharacterPreview();
	virtual void SendMessage( const char *pMessage );
	virtual ProxyUIUInt64 GetWorkshopItemIdForFile( const char *pFileName, const char *pPathID );
	virtual void ListWorkshopItems( int *pCount, ProxyUIWorkshopItem *pItems );
	virtual void ListModEntries( int *pCount, ProxyUIModEntry *pEntries );
};

static ProxyUIEngineClient s_ProxyUIEngineClient;
IProxyUIEngineClient *g_pProxyUIEngineClient = &s_ProxyUIEngineClient;

static CUtlString s_TeamState;
static CUtlVector< CUtlString > s_ControllerBindingCommands;
static CUtlString s_ControllerBindings;
static bool s_bControllerBindingsRequested;
static bool s_bTeamStateRequested;

class CDlcImageDownload
{
public:
	CDlcImageDownload( AppId_t nAppId ) : m_nAppId( nAppId ), m_bFinished( false ) {}

	void RequestAppDetails()
	{
		SendRequest( CFmtStr( "https://store.steampowered.com/api/appdetails?appids=%u&filters=basic", m_nAppId ), &CDlcImageDownload::OnHTTPRequestCompleted );
	}

	void SendRequest( const char *pszURL, void ( CDlcImageDownload::*pfnCallback )( HTTPRequestCompleted_t *, bool ) )
	{
		ISteamHTTP *pHTTP = steamapicontext ? steamapicontext->SteamHTTP() : NULL;
		HTTPRequestHandle hRequest = pHTTP ? pHTTP->CreateHTTPRequest( k_EHTTPMethodGET, pszURL ) : INVALID_HTTPREQUEST_HANDLE;
		if ( hRequest == INVALID_HTTPREQUEST_HANDLE )
		{
			m_bFinished = true;
			return;
		}

		SteamAPICall_t hCall = 0;
		if ( !pHTTP->SendHTTPRequest( hRequest, &hCall ) || !hCall )
		{
			pHTTP->ReleaseHTTPRequest( hRequest );
			m_bFinished = true;
			return;
		}

		m_CallResult.Set( hCall, this, pfnCallback );
	}

	void OnHTTPRequestCompleted( HTTPRequestCompleted_t *pResult, bool bIOFailure );
	void OnImageDownloaded( HTTPRequestCompleted_t *pResult, bool bIOFailure );

	AppId_t m_nAppId;
	bool m_bFinished;
	CCallResult< CDlcImageDownload, HTTPRequestCompleted_t > m_CallResult;
};

static CUtlVector< CDlcImageDownload * > s_DlcImageDownloads;
static CUtlVector< AppId_t > s_RequestedDlcImages;

bool ProxyUIEngineClient::IsInMultiplayerMode()
{
	if ( g_pGameRules )
		return g_pGameRules->IsMultiplayer();
	return false;
}

void ProxyUIEngineClient::ExecuteServerCommand( const char *pCommandString )
{
	BMSGameUI()->GetEngine()->ServerCmd( pCommandString );
}

void ProxyUIEngineClient::ExecuteClientCommand( const char *pCommandString )
{
	BMSGameUI()->GetEngine()->ClientCmd( pCommandString );
}

void ProxyUIEngineClient::ExecuteClientCommandUnrestricted( const char *pCommandString )
{
	BMSGameUI()->GetEngine()->ClientCmd_Unrestricted( pCommandString );
}

bool ProxyUIEngineClient::IsInGame()
{
	return BMSGameUI()->GetEngine()->IsInGame();
}

bool ProxyUIEngineClient::IsLevelMainMenuBackground()
{
	return BMSGameUI()->GetEngine()->IsLevelMainMenuBackground();
}

int ProxyUIEngineClient::GetMaxClients()
{
	return BMSGameUI()->GetEngine()->GetMaxClients();
}

const char *ProxyUIEngineClient::GetLevelName()
{
	return BMSGameUI()->GetEngine()->GetLevelName();
}

const char *ProxyUIEngineClient::GetLevelNameShort()
{
	return BMSGameUI()->GetEngine()->GetLevelNameShort();
}

int ProxyUIEngineClient::GetLevelVersion()
{
	return BMSGameUI()->GetEngine()->GetLevelVersion();
}

const char *ProxyUIEngineClient::KeyLookupBinding( const char *pBinding )
{
	return BMSGameUI()->GetEngine()->Key_LookupBinding( pBinding );
}

void ProxyUIEngineClient::KeyLookupBindingList( const char *pBinding, char *pBuffer, int nBufferSize )
{
	BMSGameUI()->GetEngine()->Key_LookupBindingList( pBinding, pBuffer, nBufferSize );
}

const char *ProxyUIEngineClient::KeyLookupBindingExact( const char *pBinding )
{
	return BMSGameUI()->GetEngine()->Key_LookupBindingExact( pBinding );
}

void ProxyUIEngineClient::KeyLookupBindingListExact( const char *pBinding, char *pBuffer, int nBufferSize )
{
	BMSGameUI()->GetEngine()->Key_LookupBindingListExact( pBinding, pBuffer, nBufferSize );
}

const char *ProxyUIEngineClient::KeyBindingForKey( int nButtonCode )
{
	return BMSGameUI()->GetEngine()->Key_BindingForKey( (ButtonCode_t)nButtonCode );
}

int ProxyUIEngineClient::GetEngineBuildNumber()
{
	return BMSGameUI()->GetEngine()->GetEngineBuildNumber();
}

const char *ProxyUIEngineClient::GetProductVersionString()
{
	return BMSGameUI()->GetEngine()->GetProductVersionString();
}

int ProxyUIEngineClient::GetClientVersion()
{
	return BMSGameUI()->GetEngine()->GetClientVersion();
}

bool ProxyUIEngineClient::IsWindowedMode()
{
	return BMSGameUI()->GetEngine()->IsWindowedMode();
}

bool ProxyUIEngineClient::IsWindowedBorderlessMode()
{
	return BMSGameUI()->GetEngine()->IsWindowedBorderlessMode();
}

const char *ProxyUIEngineClient::GetGameDirectory()
{
	return V_UnqualifiedFileName( BMSGameUI()->GetEngine()->GetGameDirectory() );
}

const char *ProxyUIEngineClient::KeyButtonCodeToString( int nButtonCode )
{
	return BMSGameUI()->GetInputSystem()->ButtonCodeToString( (ButtonCode_t)nButtonCode );
}

int ProxyUIEngineClient::KeyButtonStringToCode( const char *pButtonString )
{
	return BMSGameUI()->GetInputSystem()->StringToButtonCode( pButtonString );
}

void ProxyUIEngineClient::PlaySoundEffect( const char *pSoundName )
{
	BMSGameUI()->GetSurface()->PlaySound( pSoundName );
}

int ProxyUIEngineClient::PlayAmbientSound( const char *pSoundName, float flVolume )
{
	return BMSGameUI()->PlayAmbientSound( pSoundName, flVolume );
}

bool ProxyUIEngineClient::IsSoundStillPlaying( int nSoundId )
{
	return BMSGameUI()->IsSoundStillPlaying( nSoundId );
}

void ProxyUIEngineClient::StopSoundById( int nSoundId )
{
	BMSGameUI()->StopSoundById( nSoundId );
}

void ProxyUIEngineClient::SetVolumeById( int nSoundId, float flVolume )
{
	BMSGameUI()->SetVolumeById( nSoundId, flVolume );
}

void ProxyUIEngineClient::StopAllAmbientSounds()
{
	BMSGameUI()->StopAllAmbientSounds();
}

const char *ProxyUIEngineClient::GetLocalizedString( const char *pStringId )
{
	return BMSGameUI()->GetLocalize()->FindAsUTF8( pStringId );
}

int ProxyUIEngineClient::ReadFile( void *pOutput, int nSize, void *hFile )
{
	return BMSGameUI()->GetFileSystem()->Read( pOutput, nSize, hFile );
}

int ProxyUIEngineClient::WriteFile( const void *pInput, int nSize, void *hFile )
{
	return BMSGameUI()->GetFileSystem()->Write( pInput, nSize, hFile );
}

void *ProxyUIEngineClient::OpenFile( const char *pFileName, const char *pOptions, const char *pPathID )
{
	return BMSGameUI()->GetFileSystem()->Open( pFileName, pOptions, pPathID );
}

void ProxyUIEngineClient::CloseFile( void *hFile )
{
	BMSGameUI()->GetFileSystem()->Close( hFile );
}

void ProxyUIEngineClient::SeekFile( void *hFile, int nPosition, int nSeekType )
{
	BMSGameUI()->GetFileSystem()->Seek( hFile, nPosition, (FileSystemSeek_t)nSeekType );
}

unsigned int ProxyUIEngineClient::TellFile( void *hFile )
{
	return BMSGameUI()->GetFileSystem()->Tell( hFile );
}

unsigned int ProxyUIEngineClient::SizeFile( void *hFile )
{
	return BMSGameUI()->GetFileSystem()->Size( hFile );
}

void ProxyUIEngineClient::FlushFile( void *hFile )
{
	BMSGameUI()->GetFileSystem()->Flush( hFile );
}

bool ProxyUIEngineClient::IsDirectory( const char *pFileName, const char *pPathID )
{
	return BMSGameUI()->GetFileSystem()->IsDirectory( pFileName, pPathID );
}

float ProxyUIEngineClient::GetConsoleVariableAsFloat( const char *pName )
{
	ConVar *pVar = BMSGameUI()->GetCvar()->FindVar( pName );
	return pVar ? pVar->GetFloat() : 0.0f;
}

int ProxyUIEngineClient::GetConsoleVariableAsInt( const char *pName )
{
	ConVar *pVar = BMSGameUI()->GetCvar()->FindVar( pName );
	if ( pVar )
		return pVar->GetInt();
	return 0;
}

void ProxyUIEngineClient::SetConsoleVariableAsFloat( const char *pName, float flValue )
{
	ConVar *pVar = BMSGameUI()->GetCvar()->FindVar( pName );
	if ( pVar )
		pVar->SetValue( flValue );
}

void ProxyUIEngineClient::SetConsoleVariableAsInt( const char *pName, int nValue )
{
	ConVar *pVar = BMSGameUI()->GetCvar()->FindVar( pName );
	if ( pVar )
		pVar->SetValue( nValue );
}

void ProxyUIEngineClient::SetConsoleVariableAsBoolean( const char *pName, bool bValue )
{
	ConVar *pVar = BMSGameUI()->GetCvar()->FindVar( pName );
	if ( pVar )
		pVar->SetValue( bValue );
}

void ProxyUIEngineClient::SetConsoleVariableAsString( const char *pName, const char *pValue )
{
	ConVar *pVar = BMSGameUI()->GetCvar()->FindVar( pName );
	if ( pVar )
		pVar->SetValue( pValue );
}

void ProxyUIEngineClient::SetConsoleVariableAsVector( const char *pName, const ProxyUIVector3D &value )
{
	ConVar *pVar = BMSGameUI()->GetCvar()->FindVar( pName );
	if ( pVar )
		pVar->SetValue( Vector( value.x, value.y, value.z ) );
}

bool ProxyUIEngineClient::GetConsoleVariableAsBoolean( const char *pName )
{
	ConVar *pVar = BMSGameUI()->GetCvar()->FindVar( pName );
	return pVar ? pVar->GetBool() : false;
}

ProxyUIVector3D ProxyUIEngineClient::GetConsoleVariableAsVector( const char *pName )
{
	ConVar *pVar = BMSGameUI()->GetCvar()->FindVar( pName );
	ProxyUIVector3D result = { 0.0f, 0.0f, 0.0f };
	if ( pVar )
	{
		Vector v = pVar->GetVector();
		ProxyUIVector3D out = { v.x, v.y, v.z };
		result = out;
	}
	return result;
}

void ProxyUIEngineClient::GrabInputForGameUI()
{
	ProxyUIRootPanel *pRootPanel = GetProxyUIRootPanel();
	pRootPanel->SetKeyBoardInputEnabled( true );
	pRootPanel->SetMouseInputEnabled( true );
}

void ProxyUIEngineClient::ReleaseInputFromGameUI()
{
	ProxyUIRootPanel *pRootPanel = GetProxyUIRootPanel();
	pRootPanel->SetKeyBoardInputEnabled( false );
	pRootPanel->SetMouseInputEnabled( false );
}

bool ProxyUIEngineClient::ShouldUpdateProgressBar()
{
	return BMSGameUI()->ShouldUpdateProgressBar();
}

void ProxyUIEngineClient::SetShouldUpdateProgressBar( bool bUpdate )
{
	BMSGameUI()->SetShouldUpdateProgressBar( bUpdate );
}

bool ProxyUIEngineClient::GetRootPanelVisibility()
{
	return BMSGameUI()->GetRootPanelVisibility();
}

void ProxyUIEngineClient::SetRootPanelVisibility( bool bVisible )
{
	BMSGameUI()->SetRootPanelVisibility( bVisible );
}

void ProxyUIEngineClient::ActivateSteamOverlay( const char *pDialogName )
{
	BMSGameUI()->GetSteamFriends()->ActivateGameOverlay( pDialogName );
}

void ProxyUIEngineClient::ActivateSteamOverlayToWebPage( const char *pURL )
{
	BMSGameUI()->GetSteamFriends()->ActivateGameOverlayToWebPage( pURL );
}

void ProxyUIEngineClient::MatchmakingCancelQuery( void *hQuery )
{
	BMSGameUI()->GetSteamMatchmakingServers()->ReleaseRequest( hQuery );
}

void *ProxyUIEngineClient::RequestLANServerList()
{
	return BMSGameUI()->GetSteamMatchmakingServers()->RequestLANServerList( GetSteamApplicationId(), BMSGameUI() );
}

int ProxyUIEngineClient::GetSteamApplicationId()
{
	return BMSGameUI()->GetSteamUtils()->GetAppID();
}

void ProxyUIEngineClient::RequestKeyCapture()
{
	GetProxyUIRootPanel()->RequestKeyCapture();
}

int ProxyUIEngineClient::GetMultiplayerModelSkins( const char *pModel )
{
	return ProxyUI_GetCharacterSkinCount( ProxyUI_FindCharacter( pModel ) );
}

static inline CCharacter GetCurrentCharacter( CCharacterFile *pFile )
{
	ConVarRef cl_charactername( "cl_charactername" );
	CCharacter character = pFile->GetCharacterByName( cl_charactername.GetString() );
	if ( !character.GetRawKeyValues() )
		character = pFile->GetCharacterByIndex( 0 );
	return character;
}

void ProxyUIEngineClient::SetCurrentMultiplayerModel( const char *pModel, int nSkin )
{
	CCharacterFile *pFile = CCharacterFile::LoadCharacterFile();
	CCharacter character = GetCurrentCharacter( pFile );
	character.SetType( pModel );
	character.SetSkin( nSkin );
	ConVarRef cl_charactername( "cl_charactername" );
	cl_charactername.SetValue( character.GetName() );
	pFile->Write();
	pFile->DeleteThis();
}

void ProxyUIEngineClient::ShowCharacterPreview( const char *pModel, int nSkin, float flYaw, int x, int y, int w, int h )
{
	GetProxyUIRootPanel()->ShowCharacterPreview( pModel, nSkin, flYaw, x, y, w, h );
}

void ProxyUIEngineClient::HideCharacterPreview()
{
	GetProxyUIRootPanel()->HideCharacterPreview();
}

unsigned int ProxyUIEngineClient::CompareExchangeShareableTextureLock( unsigned int nExchange, unsigned int nComparand )
{
	return GetProxyUIRootPanel()->CompareExchangeShareableTextureLock( nExchange, nComparand );
}

unsigned int ProxyUIEngineClient::LoadShareableTextureLock()
{
	return GetProxyUIRootPanel()->LoadShareableTextureLock();
}

const char *ProxyUIEngineClient::GetConsoleVariableAsString( const char *pName )
{
	ConVar *pVar = BMSGameUI()->GetCvar()->FindVar( pName );
	if ( pVar )
		return pVar->GetString();
	return "";
}

void ProxyUIEngineClient::GetMainMenuBackgroundName( char *pBuffer, int nBufferSize )
{
	memset( pBuffer, 0, nBufferSize );
	BMSGameUI()->GetEngine()->GetMainMenuBackgroundName( pBuffer, nBufferSize );
}

void ProxyUIEngineClient::GetChapterName( char *pBuffer, int nBufferSize )
{
	memset( pBuffer, 0, nBufferSize );
	BMSGameUI()->GetEngine()->GetChapterName( pBuffer, nBufferSize );
}

IProxyUIEngineClient *GetProxyUIEngineClient()
{
	return g_pProxyUIEngineClient;
}

bool ProxyUI_IsOldGameUI()
{
	return CommandLine()->FindParm( "-oldgameui" ) != 0;
}

void ProxyUI_RequestTeamSelection()
{
	BMSGameUI()->RequestTeamSelection();
}

void ProxyUI_SendMessage( ProxyUIMessage &message )
{
	const char *pszMessage = message.GetString();
	BMSGameUI()->SendMessage( pszMessage );
}

void ProxyUI_SendTeamState()
{
	ProxyUIMessage message( "teamStateChanged" );
	message.AddBool( "isTeamplay", g_pGameRules && g_pGameRules->IsTeamplay() );

	ConVarRef mp_allowspectators( "mp_allowspectators" );
	message.AddBool( "allowSpectators", !mp_allowspectators.IsValid() || mp_allowspectators.GetBool() );

	C_BasePlayer *pPlayer = C_BasePlayer::GetLocalPlayer();
	message.AddInt( "localTeam", pPlayer ? pPlayer->GetTeamNumber() : -1 );
	message.AddBool( "isLocalPlayerPlaying", pPlayer && pPlayer->IsAlive() && pPlayer->GetObserverMode() == OBS_MODE_NONE );

	int nTeamPlayerCounts[4];
	memset( nTeamPlayerCounts, 0, sizeof( nTeamPlayerCounts ) );
	if ( g_PR )
	{
		for ( int i = 1; i <= gpGlobals->maxClients; i++ )
		{
			if ( !g_PR->IsConnected( i ) )
				continue;

			int nTeam = g_PR->GetTeam( i );
			if ( nTeam >= 0 && (size_t)nTeam < ARRAYSIZE( nTeamPlayerCounts ) )
				nTeamPlayerCounts[nTeam]++;
		}
	}

	message.BeginArray( "teamPlayerCounts" );
	for ( size_t i = 0; i < ARRAYSIZE( nTeamPlayerCounts ); i++ )
		message.AddInt( NULL, nTeamPlayerCounts[i] );
	message.EndArray();

	const char *pszMessage = message.GetString();
	if ( s_bTeamStateRequested || !s_TeamState.IsEqual_CaseSensitive( pszMessage ) )
	{
		if ( !BMSGameUI()->SendMessage( pszMessage ) )
			return;
		s_TeamState = pszMessage;
		s_bTeamStateRequested = false;
	}
}

struct ProxyUICurrentServer_t
{
	uint16 m_usQueryPort;
	uint16 m_usConnectionPort;
	uint32 m_unIP;
};

static ProxyUICurrentServer_t s_CurrentServer;

static AppId_t GetSteamAppID()
{
	return ( steamapicontext && steamapicontext->SteamUtils() ) ? steamapicontext->SteamUtils()->GetAppID() : 0;
}
static bool s_bServerHistoryChanged;

void ProxyUI_OnConnectToServer( uint32 unIP, int nConnectionPort, int nQueryPort )
{
	INetChannelInfo *pNetChannel = BMSGameUI()->GetEngine()->GetNetChannelInfo();
	if ( !unIP || !nQueryPort || !pNetChannel || pNetChannel->IsLoopback() )
		return;

	s_CurrentServer.m_unIP = DWordSwap( unIP );
	s_CurrentServer.m_usConnectionPort = nConnectionPort;
	s_CurrentServer.m_usQueryPort = nQueryPort;
#ifdef _MSC_VER
	ISteamMatchmaking *pMatchmaking = steamapicontext ? steamapicontext->SteamMatchmaking() : NULL;
	if ( pMatchmaking )
	{
		int64 tNow = _time64( NULL );
		pMatchmaking->AddFavoriteGame( GetSteamAppID(),
			s_CurrentServer.m_unIP, s_CurrentServer.m_usConnectionPort, s_CurrentServer.m_usQueryPort, k_unFavoriteFlagHistory, tNow );
	}
#else
	if ( steamapicontext )
	{
		if ( steamapicontext->SteamMatchmaking() )
			steamapicontext->SteamMatchmaking()->AddFavoriteGame( GetSteamAppID(),
				s_CurrentServer.m_unIP, s_CurrentServer.m_usConnectionPort, s_CurrentServer.m_usQueryPort, k_unFavoriteFlagHistory, time( NULL ) );
	}
#endif
	s_bServerHistoryChanged = true;
}

void ProxyUI_OnDisconnectFromServer()
{
	if ( s_CurrentServer.m_unIP )
	{
		s_CurrentServer.m_unIP = 0;
		s_CurrentServer.m_usConnectionPort = 0;
		s_CurrentServer.m_usQueryPort = 0;
		s_bServerHistoryChanged = true;
	}
}

// Steam Input action names for console commands (link 532)
const char *SteamInput_GetDigitalActionForCommand( const char *pszCommand );
const char *SteamInput_GetAnalogActionForCommand( const char *pszCommand );
// init_0283.cpp
wchar_t BmsUI_GetControllerGlyph( EInputActionOrigin origin );

static double s_flNextControllerBindingsUpdate;

#ifdef _MSC_VER
__declspec(noinline)
#endif
EInputActionOrigin GetActionOrigin( ISteamInput *pSteamInput, InputHandle_t hController, const char *pszActionSet, const char *pszAction, bool bAnalog )
{
	InputActionSetHandle_t hActionSet = pSteamInput->GetActionSetHandle( pszActionSet );
	if ( hActionSet )
	{
		EInputActionOrigin origins[STEAM_INPUT_MAX_ORIGINS];
		int nCount;
		if ( bAnalog )
		{
			InputAnalogActionHandle_t hAction = pSteamInput->GetAnalogActionHandle( pszAction );
			if ( !hAction )
				return k_EInputActionOrigin_None;
			nCount = pSteamInput->GetAnalogActionOrigins( hController, hActionSet, hAction, origins );
		}
		else
		{
			InputDigitalActionHandle_t hAction = pSteamInput->GetDigitalActionHandle( pszAction );
			if ( !hAction )
				return k_EInputActionOrigin_None;
			nCount = pSteamInput->GetDigitalActionOrigins( hController, hActionSet, hAction, origins );
		}
		if ( nCount > 0 )
			return origins[0];
	}
	return k_EInputActionOrigin_None;
}

static FORCEINLINE EInputActionOrigin GetDigitalActionOriginInline( ISteamInput *pSteamInput, InputHandle_t hController, const char *pszActionSet, const char *pszAction )
{
	InputActionSetHandle_t hActionSet = pSteamInput->GetActionSetHandle( pszActionSet );
	if ( hActionSet )
	{
		InputDigitalActionHandle_t hAction = pSteamInput->GetDigitalActionHandle( pszAction );
		if ( hAction )
		{
			EInputActionOrigin origins[STEAM_INPUT_MAX_ORIGINS];
			if ( pSteamInput->GetDigitalActionOrigins( hController, hActionSet, hAction, origins ) > 0 )
				return origins[0];
		}
	}
	return k_EInputActionOrigin_None;
}


void ProxyUI_UpdateControllerBindings()
{
	if ( s_ControllerBindingCommands.Count() == 0 )
		return;

	double flTime = Plat_FloatTime();
	if ( !s_bControllerBindingsRequested && flTime < s_flNextControllerBindingsUpdate )
		return;
	s_flNextControllerBindingsUpdate = flTime + 0.5f;

	IInputSystem *pInputSystem = BMSGameUI()->GetInputSystem();
	ISteamInput *pSteamInput = SteamInput();
	InputHandle_t hController = ( pInputSystem && pSteamInput && pInputSystem->IsSteamInputActive() )
#ifdef BMS_WIN32_INPUT
		? pInputSystem->GetSteamControllerHandle( pInputSystem->GetActiveControllerIndex() )
#else
		? pInputSystem->GetSteamControllerHandle( pInputSystem->GetLastActiveController() )
#endif
		: 0;

	ProxyUIMessage message( "controllerBindingsChanged" );
	message.AddBool( "isControllerConnected", hController != 0 );
	message.BeginObject( "bindings" );
	for ( int i = 0; i < s_ControllerBindingCommands.Count(); i++ )
	{
		const char *pszCommand = s_ControllerBindingCommands[i].Get();
		if ( !hController )
			continue;

		EInputActionOrigin origin = k_EInputActionOrigin_None;
		const char *pszAction = SteamInput_GetDigitalActionForCommand( pszCommand );
		if ( pszAction )
		{
			origin = GetDigitalActionOriginInline( pSteamInput, hController, "FPSControls", pszAction );
			if ( origin == k_EInputActionOrigin_None && !V_strcmp( pszAction, "chooseteam" ) )
				origin = GetActionOrigin( pSteamInput, hController, "SpectatorControls", pszAction, false );
		}
		else
		{
			pszAction = SteamInput_GetAnalogActionForCommand( pszCommand );
			if ( pszAction )
				origin = GetActionOrigin( pSteamInput, hController, "FPSControls", pszAction, true );
		}

		if ( origin == k_EInputActionOrigin_None )
			continue;

		wchar_t wszGlyph[] = { BmsUI_GetControllerGlyph( origin ), 0 };
		char szGlyph[8] = "";
		if ( wszGlyph[0] )
			#ifdef WIN32
			Q_UnicodeToUTF8( wszGlyph, szGlyph, sizeof( szGlyph ) );
#else
			Q_UTF32ToUTF8( wszGlyph, szGlyph, sizeof( szGlyph ) );
#endif
		const char *pszDescription = pSteamInput->GetStringForActionOrigin( origin );

		message.BeginObject( pszCommand );
		message.AddString( "glyph", szGlyph );
		message.AddString( "description", pszDescription ? pszDescription : "" );
		message.EndObject();
	}
	message.EndObject();

	const char *pszMessage = message.GetString();
	if ( s_bControllerBindingsRequested || !s_ControllerBindings.IsEqual_CaseSensitive( pszMessage ) )
	{
		if ( !BMSGameUI()->SendMessage( pszMessage ) )
			return;
		s_ControllerBindings = pszMessage;
		s_bControllerBindingsRequested = false;
	}
}

static inline CUtlString FormatServerAddress( uint32 unIP, uint16 usPort )
{
	return CUtlString( CFmtStr( "%u.%u.%u.%u:%u", unIP >> 24, ( unIP >> 16 ) & 0xff, ( unIP >> 8 ) & 0xff, unIP & 0xff, usPort ) );
}

static bool IsServerForThisApp( AppId_t nAppID )
{
#ifdef _MSC_VER
	return nAppID == 0 || nAppID == GetSteamAppID();
#else
	return nAppID == 0 || ( steamapicontext && steamapicontext->SteamUtils() && nAppID == steamapicontext->SteamUtils()->GetAppID() );
#endif
}

void ProxyUI_UpdateServerHistory()
{
	if ( !s_bServerHistoryChanged )
		return;

	ProxyUIMessage message( "favoriteServersChanged" );
	message.BeginArray( "servers" );
	ISteamMatchmaking *pMatchmaking = steamapicontext ? steamapicontext->SteamMatchmaking() : NULL;
	if ( pMatchmaking )
	{
		int nFavorites = pMatchmaking->GetFavoriteGameCount();
		for ( int i = 0; i < nFavorites; i++ )
		{
			AppId_t nAppID;
			uint32 unIP;
			uint16 usConnectionPort;
			uint16 usQueryPort;
			uint32 unFlags;
			uint32 rTime32LastPlayedOnServer;
			if ( !pMatchmaking->GetFavoriteGame( i, &nAppID, &unIP, &usConnectionPort, &usQueryPort, &unFlags, &rTime32LastPlayedOnServer ) ||
				!IsServerForThisApp( nAppID ) )
				continue;

			message.BeginObject( NULL );
			message.AddString( "address", FormatServerAddress( unIP, usConnectionPort ).Get() );
			message.AddInt( "queryPort", usQueryPort );
			message.AddBool( "isFavorite", ( unFlags & k_unFavoriteFlagFavorite ) != 0 );
			message.AddBool( "isHistory", ( unFlags & k_unFavoriteFlagHistory ) != 0 );
			message.AddInt( "lastPlayed", rTime32LastPlayedOnServer );
			message.EndObject();
		}
	}
	message.EndArray();

	if ( s_CurrentServer.m_unIP )
	{
		message.BeginObject( "currentServer" );
		message.AddString( "address", FormatServerAddress( s_CurrentServer.m_unIP, s_CurrentServer.m_usConnectionPort ).Get() );
		message.AddInt( "queryPort", s_CurrentServer.m_usQueryPort );
		message.EndObject();
	}

	const char *pszMessage = message.GetString();
	if ( BMSGameUI()->SendMessage( pszMessage ) )
		s_bServerHistoryChanged = false;
}

ProxyUIEngineClient::~ProxyUIEngineClient()
{
}

int ProxyUI_GetServerFilters( MatchMakingKeyValuePair_t **ppFilters )
{
	static CUtlVector< MatchMakingKeyValuePair_t > s_Filters;
	if ( s_Filters.Count() == 0 )
	{
		MatchMakingKeyValuePair_t filter;
		V_snprintf( filter.m_szKey, sizeof( filter.m_szKey ), "gamedir" );
		V_snprintf( filter.m_szValue, sizeof( filter.m_szValue ), "%s", V_UnqualifiedFileName( BMSGameUI()->GetEngine()->GetGameDirectory() ) );
		s_Filters.AddToTail( filter );
		V_snprintf( filter.m_szKey, sizeof( filter.m_szKey ), "version_match" );
		V_snprintf( filter.m_szValue, sizeof( filter.m_szValue ), "%s", BMSGameUI()->GetEngine()->GetProductVersionString() );
		s_Filters.AddToTail( filter );
	}
	*ppFilters = s_Filters.Base();
	return s_Filters.Count();
}

void *ProxyUIEngineClient::RequestFavoritesServerList()
{
	MatchMakingKeyValuePair_t *pFilters;
	int nFilters = ProxyUI_GetServerFilters( &pFilters );
	return BMSGameUI()->GetSteamMatchmakingServers()->RequestFavoritesServerList( GetSteamApplicationId(), &pFilters, nFilters, BMSGameUI() );
}

void *ProxyUIEngineClient::RequestFriendsServerList()
{
	MatchMakingKeyValuePair_t *pFilters;
	int nFilters = ProxyUI_GetServerFilters( &pFilters );
	return BMSGameUI()->GetSteamMatchmakingServers()->RequestFriendsServerList( GetSteamApplicationId(), &pFilters, nFilters, BMSGameUI() );
}

void *ProxyUIEngineClient::RequestHistoryServerList()
{
	MatchMakingKeyValuePair_t *pFilters;
	int nFilters = ProxyUI_GetServerFilters( &pFilters );
	return BMSGameUI()->GetSteamMatchmakingServers()->RequestHistoryServerList( GetSteamApplicationId(), &pFilters, nFilters, BMSGameUI() );
}

void *ProxyUIEngineClient::RequestInternetServerList()
{
	MatchMakingKeyValuePair_t *pFilters;
	int nFilters = ProxyUI_GetServerFilters( &pFilters );
	return BMSGameUI()->GetSteamMatchmakingServers()->RequestInternetServerList( GetSteamApplicationId(), &pFilters, nFilters, BMSGameUI() );
}

void *ProxyUIEngineClient::RequestSpectatorServerList()
{
	MatchMakingKeyValuePair_t *pFilters;
	int nFilters = ProxyUI_GetServerFilters( &pFilters );
	return BMSGameUI()->GetSteamMatchmakingServers()->RequestSpectatorServerList( GetSteamApplicationId(), &pFilters, nFilters, BMSGameUI() );
}

void ProxyUIEngineClient::GetCurrentMultiplayerModel( ProxyUIMultiplayerModel *pModel )
{
	CCharacterFile *pFile = CCharacterFile::LoadCharacterFile();
	CCharacter character = GetCurrentCharacter( pFile );
	V_strncpy( pModel->name, character.GetName(), sizeof( pModel->name ) );
	V_strncpy( pModel->model, character.GetType(), sizeof( pModel->model ) );
	pModel->skins = character.GetSkin();
	pFile->DeleteThis();
}

void ProxyUIEngineClient::ListVideoModes( int *pCount, ProxyUIVideoModeDescription *pModes )
{
	int nCount = 0;
	vmode_t *pVideoModes = NULL;
	BMSGameUI()->GetEngine()->GetVideoModes( nCount, pVideoModes );
#if defined( OSX )
	// The current backbuffer may have dimensions outside the display's mode list.
	// Include it so the resolution selector can display its current value.
	int nCurrentModeIndex = -1;
	ProxyUIVideoModeDescription currentMode = { 0, 0, 32, 0 };
	BMSGameUI()->GetSurface()->GetScreenSize( currentMode.width, currentMode.height );
	if ( currentMode.width > 0 && currentMode.height > 0 )
	{
		nCurrentModeIndex = 0;
		while ( nCurrentModeIndex < nCount )
		{
			const vmode_t &mode = pVideoModes[nCurrentModeIndex];
			if ( mode.width > currentMode.width ||
			     ( mode.width == currentMode.width && mode.height > currentMode.height ) )
				break;
			if ( mode.width == currentMode.width && mode.height == currentMode.height )
			{
				nCurrentModeIndex = -1;
				break;
			}
			++nCurrentModeIndex;
		}
	}
#endif

	if ( pCount )
		*pCount = nCount;
	if ( pModes )
	{
		if ( pVideoModes )
			memcpy( pModes, pVideoModes, nCount * sizeof( ProxyUIVideoModeDescription ) );
		else
			memset( pModes, 0, nCount * sizeof( ProxyUIVideoModeDescription ) );
	}

#if defined( OSX )
	if ( nCurrentModeIndex >= 0 )
	{
		if ( pCount )
			++*pCount;
		if ( pModes )
		{
			memmove( pModes + nCurrentModeIndex + 1, pModes + nCurrentModeIndex,
			         ( nCount - nCurrentModeIndex ) * sizeof( *pModes ) );
			pModes[nCurrentModeIndex] = currentMode;
		}
	}
#endif
}

void ProxyUIEngineClient::ListConsoleSuggestions( const char *pCommand, const char *pPartialArgument, char *pBuffer, int nBufferSize )
{
	ICvar *pCvar = BMSGameUI()->GetCvar();
	memset( pBuffer, 0, nBufferSize );

	CUtlString command( pCommand );
	command.Trim();
	const char *pszCommand = command.Get();
	CUtlString partial( pPartialArgument );
	partial.Trim();

	CUtlVector< CUtlString > suggestions;
	ConCommand *pConCommand = pCvar->FindCommand( pszCommand );
	if ( pConCommand && pConCommand->CanAutoComplete() )
	{
		CUtlString full = command + " " + partial;
		const char *pszFull = full.Get();
		pConCommand->AutoCompleteSuggest( pszFull, suggestions );
		for ( CUtlString &suggestion : suggestions )
		{
			suggestion = suggestion.Right( suggestion.Length() - V_strlen( pConCommand->GetName() ) - 1 );
		}
	}

	std::sort( suggestions.begin(), suggestions.end(), []( const CUtlString &a, const CUtlString &b ) { return V_stricmp( a.Get(), b.Get() ) < 0; } );

	for ( int i = 0; i < suggestions.Count(); i++ )
	{
		const char *pszSuggestion = suggestions[i].Get();
		V_strncat( pBuffer, pszSuggestion, nBufferSize - V_strlen( pBuffer ) - V_strlen( pszSuggestion ) - 1 );
		if ( i < suggestions.Count() - 1 )
			V_strncat( pBuffer, "\n", nBufferSize - V_strlen( pBuffer ) - 2 );
	}
}

void ProxyUIEngineClient::ListDirectoryEntries( const char *pWildCard, char *pBuffer, int nBufferSize, const char *pPathID )
{
	IFileSystem *pFileSystem = BMSGameUI()->GetFileSystem();
	memset( pBuffer, 0, nBufferSize );

	char szDirectory[MAX_PATH];
	V_strncpy( szDirectory, pWildCard, sizeof( szDirectory ) );
	V_StripFilename( szDirectory );

	char szPath[MAX_PATH];
	FileFindHandle_t hFind = FILESYSTEM_INVALID_FIND_HANDLE;
	CUtlVector< CUtlString > entries;
	for ( const char *pFileName = pFileSystem->FindFirstEx( pWildCard, pPathID, &hFind );
		pFileName && hFind != FILESYSTEM_INVALID_FIND_HANDLE;
		pFileName = pFileSystem->FindNext( hFind ) )
	{
		V_ComposeFileName( szDirectory, pFileName, szPath, sizeof( szPath ) );
		entries.AddToTail( CUtlString( szPath ) );
	}
	pFileSystem->FindClose( hFind );

	std::sort( entries.begin(), entries.end(), []( const CUtlString &a, const CUtlString &b ) { return V_stricmp( a.Get(), b.Get() ) < 0; } );

	for ( int i = 0; i < entries.Count(); i++ )
	{
		char szEntry[2048];
		V_strncpy( szEntry, entries[i].Get(), sizeof( szEntry ) - 1 );
		for ( int j = 0; j < V_strlen( szEntry ); j++ )
		{
			if ( szEntry[j] == '\\' )
				szEntry[j] = '/';
		}

		const char *pszName = strrchr( szEntry, '/' );
		if ( pszName )
		{
			pszName++;
			if ( !strcmp( pszName, "." ) || !strcmp( pszName, ".." ) )
				continue;
		}

		V_strncat( pBuffer, szEntry, nBufferSize - V_strlen( pBuffer ) - V_strlen( szEntry ) - 1 );
		if ( i < entries.Count() - 1 )
			V_strncat( pBuffer, ":", nBufferSize - V_strlen( pBuffer ) - 2 );
	}
}

void ProxyUIEngineClient::ListConsoleAutocompleteEntries( const char *pPartialCommand, char *pBuffer, int nBufferSize )
{
	ICvar *pCvar = BMSGameUI()->GetCvar();
	memset( pBuffer, 0, nBufferSize );

	CUtlString partial( pPartialCommand );
	partial.Trim();
	const char *pszPartial = partial.Get();

	CUtlVector< CUtlString > entries;
	for ( ConCommandBase *pCommand = pCvar->GetCommands(); pCommand; pCommand = pCommand->GetNext() )
	{
		if ( pCommand->IsFlagSet( FCVAR_DEVELOPMENTONLY ) || pCommand->IsFlagSet( FCVAR_HIDDEN ) )
			continue;

		if ( V_strnicmp( pszPartial, pCommand->GetName(), V_strlen( pszPartial ) ) )
			continue;

		if ( pCommand->IsCommand() )
		{
			entries.AddToTail( CUtlString( pCommand->GetName() ) );
		}
		else
		{
			ConVar *pVar = dynamic_cast< ConVar * >( pCommand );
			ConVar_ServerBounded *pBounded = dynamic_cast< ConVar_ServerBounded * >( pVar );
			char szEntry[1024];
			if ( pBounded || pVar->IsFlagSet( FCVAR_NEVER_AS_STRING ) )
			{
				int intVal = pBounded ? pBounded->GetInt() : pVar->GetInt();
				float floatVal = pBounded ? pBounded->GetFloat() : pVar->GetFloat();
				if ( floatVal == intVal )
					V_snprintf( szEntry, sizeof( szEntry ), "%s %d", pVar->GetName(), intVal );
				else
					V_snprintf( szEntry, sizeof( szEntry ), "%s %f", pVar->GetName(), floatVal );
			}
			else
			{
				V_snprintf( szEntry, sizeof( szEntry ), "%s %s", pVar->GetName(), pVar->GetString() );
			}
			entries.AddToTail( CUtlString( szEntry ) );
		}
	}

	std::sort( entries.begin(), entries.end(), []( const CUtlString &a, const CUtlString &b ) { return V_stricmp( a.Get(), b.Get() ) < 0; } );

	for ( int i = 0; i < entries.Count(); i++ )
	{
		const char *pszEntry = entries[i].Get();
		V_strncat( pBuffer, pszEntry, nBufferSize - V_strlen( pBuffer ) - V_strlen( pszEntry ) - 1 );
		if ( i < entries.Count() - 1 )
			V_strncat( pBuffer, "\n", nBufferSize - V_strlen( pBuffer ) - 2 );
	}
}

void ProxyUIEngineClient::LoadVTFImage( const char *pFileName, int *pWidth, int *pHeight, unsigned char *pData )
{
	IFileSystem *pFileSystem = BMSGameUI()->GetFileSystem();
	FileHandle_t hFile = pFileSystem->Open( pFileName, "rb", "GAME" );
	if ( !hFile )
	{
		*pWidth = 0;
		*pHeight = 0;
		return;
	}

	CUtlBuffer buf( 0, 0, 0 );
	buf.EnsureCapacity( pFileSystem->Size( hFile ) );
	int nBytesRead = pFileSystem->Read( buf.Base(), pFileSystem->Size( hFile ), hFile );
	pFileSystem->Close( hFile );
	buf.SeekPut( CUtlBuffer::SEEK_HEAD, nBytesRead );

	bool bHeaderOnly = ( pData == NULL );
	IVTFTexture *pTexture = CreateVTFTexture();
	if ( !pTexture->Unserialize( buf, bHeaderOnly ) )
	{
		DestroyVTFTexture( pTexture );
		*pWidth = 0;
		*pHeight = 0;
		return;
	}

	*pWidth = pTexture->Width();
	*pHeight = pTexture->Height();
	if ( !bHeaderOnly )
	{
		pTexture->ConvertImageFormat( IMAGE_FORMAT_RGBA8888, false );
		int nSize = pTexture->Width() * pTexture->Height() * 4;
		unsigned char *pSrc = pTexture->ImageData();
		memcpy( pData, pSrc, nSize );
	}
	DestroyVTFTexture( pTexture );
}

void ProxyUIEngineClient::LoadTGAImage( const char *pFileName, int *pWidth, int *pHeight, unsigned char *pData )
{
	*pWidth = 0;
	*pHeight = 0;
	if ( pData )
	{
		int nWidth = 0;
		int nHeight = 0;
		CUtlMemory< unsigned char > image;
		if ( TGALoader::LoadRGBA8888( pFileName, image, nWidth, nHeight ) )
		{
			*pWidth = nWidth;
			*pHeight = nHeight;
			memcpy( pData, image.Base(), nWidth * nHeight * 4 );
		}
	}
	else
	{
		ImageFormat format = IMAGE_FORMAT_UNKNOWN;
		float flGamma = 2.2f;
		TGALoader::GetInfo( pFileName, pWidth, pHeight, &format, &flGamma );
	}
}

bool ProxyUIEngineClient::RemoveSaveEntry( const char *pSaveEntryName )
{
	char szFileName[MAX_PATH];
	IFileSystem *pFileSystem = BMSGameUI()->GetFileSystem();
	V_sprintf_safe( szFileName, "save/%s.sav", pSaveEntryName );
	if ( pFileSystem->FileExists( szFileName, "MOD" ) )
	{
		pFileSystem->RemoveFile( szFileName, "MOD" );
		V_sprintf_safe( szFileName, "save/%s.tga", pSaveEntryName );
		if ( pFileSystem->FileExists( szFileName, "MOD" ) )
			pFileSystem->RemoveFile( szFileName, "MOD" );
		return true;
	}
	return false;
}

void ProxyUIEngineClient::ListAchievementEntries( int *pCount, ProxyUIAchievementEntry *pEntries )
{
	IAchievementMgr *pAchievementMgr = BMSGameUI()->GetAchievementMgr();
	int nCount = pAchievementMgr->GetAchievementCount();
	*pCount = nCount;
	if ( !pEntries )
		return;

	for ( int i = 0; i < nCount; i++ )
	{
		IAchievement *pAchievement = pAchievementMgr->GetAchievementByIndex( i );
		ProxyUIAchievementEntry *pEntry = &pEntries[i];
		memset( pEntry, 0, sizeof( *pEntry ) );
		int nNameLen = Min( (int)sizeof( pEntry->name ), V_strlen( pAchievement->GetName() ) );
		const char *pszName = pAchievement->GetName();
		memcpy( pEntry->name, pszName, nNameLen );
		pEntry->isAchieved = pAchievement->IsAchieved();
		pEntry->goal = pAchievement->GetGoal();
		pEntry->count = pEntry->isAchieved ? pEntry->goal : pAchievement->GetCount();
		pEntry->shouldHideUntilAchieved = pAchievement->ShouldHideUntilAchieved();
	}
}

static bool GetHTTPResponseBody( HTTPRequestCompleted_t *pResult, bool bIOFailure, CUtlBuffer &buf )
{
	ISteamHTTP *pHTTP = steamapicontext->SteamHTTP();
	bool bSuccess = !bIOFailure && pResult->m_bRequestSuccessful && pResult->m_eStatusCode == k_EHTTPStatusCode200OK &&
		pResult->m_unBodySize > 0 && pResult->m_unBodySize <= 8 * 1024 * 1024;
	if ( bSuccess )
	{
		buf.EnsureCapacity( pResult->m_unBodySize + 1 );
		bSuccess = pHTTP->GetHTTPResponseBodyData( pResult->m_hRequest, (uint8 *)buf.Base(), pResult->m_unBodySize );
		if ( bSuccess )
			buf.SeekPut( CUtlBuffer::SEEK_HEAD, pResult->m_unBodySize );
	}
	pHTTP->ReleaseHTTPRequest( pResult->m_hRequest );
	return bSuccess;
}

static bool GetHeaderImageURL( const char *pszJSON, CUtlString &url )
{
	const char *pKey = strstr( pszJSON, "\"header_image\"" );
	if ( !pKey )
		return false;

	const char *pch = strchr( pKey + 14, '"' );
	if ( !pch )
		return false;

	CUtlBuffer buf;
	for ( ++pch; *pch != '"' && *pch; ++pch )
	{
		if ( *pch == '\\' )
		{
			if ( pch[1] != '/' )
				return false;
			++pch;
		}
		buf.PutChar( *pch );
	}
	buf.PutChar( 0 );
	url = (const char *)buf.Base();

	const char *pszURL = url.Get();
	if ( V_strnicmp( pszURL, "https://", 8 ) )
		return false;

	pszURL += 8;
	const char *pSlash = strchr( pszURL, '/' );
	if ( !pSlash || pSlash - pszURL >= 256 )
		return false;

	char szHost[256];
	V_strncpy( szHost, pszURL, pSlash - pszURL + 1 );
	int nLen = strlen( szHost );
	return ( nLen > 16 && !V_stricmp( szHost + nLen - 16, ".steamstatic.com" ) ) || !V_stricmp( szHost, "steamcdn-a.akamaihd.net" );
}

void CDlcImageDownload::OnImageDownloaded( HTTPRequestCompleted_t *pResult, bool bIOFailure )
{
	CUtlBuffer buf;
	if ( GetHTTPResponseBody( pResult, bIOFailure, buf ) && buf.TellPut() > 3 )
	{
		const unsigned char *pData = (const unsigned char *)buf.Base();
		if ( pData[0] == 0xFF && pData[1] == 0xD8 && pData[2] == 0xFF )
		{
			g_pFullFileSystem->CreateDirHierarchy( "cache/dlc", "MOD" );
			g_pFullFileSystem->WriteFile( CFmtStr( "%s/%u.jpg", "cache/dlc", m_nAppId ), "MOD", buf );
		}
	}
	m_bFinished = true;
}

void CDlcImageDownload::OnHTTPRequestCompleted( HTTPRequestCompleted_t *pResult, bool bIOFailure )
{
	CUtlBuffer buf;
	CUtlString url;
	if ( GetHTTPResponseBody( pResult, bIOFailure, buf ) )
	{
		buf.PutChar( 0 );
		GetHeaderImageURL( (const char *)buf.Base(), url );
	}

	if ( url.IsEmpty() )
		url = CFmtStr( "https://cdn.cloudflare.steamstatic.com/steam/apps/%u/header.jpg", m_nAppId );

	SendRequest( url.Get(), &CDlcImageDownload::OnImageDownloaded );
}

static void RequestDlcImage( AppId_t nAppId )
{
	for ( int i = s_DlcImageDownloads.Count() - 1; i >= 0; i-- )
	{
		if ( s_DlcImageDownloads[i]->m_bFinished )
		{
			delete s_DlcImageDownloads[i];
			s_DlcImageDownloads.Remove( i );
		}
	}

	if ( s_RequestedDlcImages.HasElement( nAppId ) )
		return;

	s_RequestedDlcImages.AddToTail( nAppId );

	if ( g_pFullFileSystem->FileExists( CFmtStr( "%s/%u.jpg", "cache/dlc", nAppId ), "MOD" ) )
		return;

	CDlcImageDownload *pDownload = new CDlcImageDownload( nAppId );
	s_DlcImageDownloads.AddToTail( pDownload );
	pDownload->RequestAppDetails();
}

void ProxyUIEngineClient::ListDlcEntries( int *pCount, ProxyUIDlcEntry *pEntries )
{
	ISteamApps *pSteamApps = SteamApps();
	int nCount = pSteamApps ? pSteamApps->GetDLCCount() : 0;
	*pCount = nCount;
	if ( !pEntries )
		return;

	for ( int i = 0; i < nCount; i++ )
	{
		ProxyUIDlcEntry *pEntry = &pEntries[i];
		memset( pEntry, 0, sizeof( *pEntry ) );
		AppId_t nAppId = 0;
		bool bAvailable = false;
		if ( !pSteamApps->BGetDLCDataByIndex( i, &nAppId, &bAvailable, pEntry->name, sizeof( pEntry->name ) ) )
			continue;

		pEntry->appId = nAppId;
		pEntry->isOwned = pSteamApps->BIsSubscribedApp( nAppId );
		pEntry->isInstalled = pSteamApps->BIsDlcInstalled( nAppId );
		if ( pEntry->isOwned )
			RequestDlcImage( nAppId );
	}
}

const char *ProxyUIEngineClient::GetControllerType()
{
	ISteamUtils *pSteamUtils = BMSGameUI()->GetSteamUtils();
	bool bSteamDeck = pSteamUtils && pSteamUtils->IsSteamRunningOnSteamDeck();

	IInputSystem *pInputSystem = BMSGameUI()->GetInputSystem();
	ISteamInput *pSteamInput = SteamInput();
	if ( pInputSystem && pSteamInput && pInputSystem->IsSteamInputActive() )
	{
		int nController = pInputSystem->GetLastActiveController();
		InputHandle_t hController = pInputSystem->GetSteamControllerHandle( nController );
		if ( hController )
		{
			// The Steamworks headers predate the Steam Deck: 14 is its input type, and its origins
			// are at or past k_EInputActionOrigin_Count
			ESteamInputType eType = pSteamInput->GetInputTypeForHandle( hController );
			if ( eType == (ESteamInputType)14 )
				return "steamdeck";

			if ( bSteamDeck )
			{
				EInputActionOrigin eOrigin = pInputSystem->GetSteamInputActionOrigin( nController, "menu_select", false );
				if ( eOrigin == k_EInputActionOrigin_None || eOrigin >= k_EInputActionOrigin_Count )
					return "steamdeck";
			}

			switch ( eType )
			{
			case k_ESteamInputType_XBox360Controller:
			case k_ESteamInputType_XBoxOneController:
				return "xbox";
			case k_ESteamInputType_PS3Controller:
			case k_ESteamInputType_PS4Controller:
				return "playstation4";
			case k_ESteamInputType_PS5Controller:
				return "playstation5";
			case k_ESteamInputType_SwitchJoyConPair:
			case k_ESteamInputType_SwitchJoyConSingle:
			case k_ESteamInputType_SwitchProController:
				if ( pInputSystem->GetSteamInputActionOrigin( nController, "menu_select", false ) == k_EInputActionOrigin_Switch_B )
					return "nintendo-positional";
				return "nintendo";
			case k_ESteamInputType_SteamController:
				return bSteamDeck ? "steamdeck" : "steamcontroller";
			case k_ESteamInputType_GenericGamepad:
				return "generic";
			default:
				break;
			}
		}
	}

	return bSteamDeck ? "steamdeck" : "";
}

CON_COMMAND( bms_ui_controllerinfo, "Print the Steam Input state the UI picks button glyphs from." )
{
	ISteamUtils *pSteamUtils = BMSGameUI()->GetSteamUtils();
	IInputSystem *pInputSystem = BMSGameUI()->GetInputSystem();
	ISteamInput *pSteamInput = SteamInput();
	Msg( "steam deck: %d\n", ( pSteamUtils && pSteamUtils->IsSteamRunningOnSteamDeck() ) ? 1 : 0 );
	Msg( "steam input active: %d\n", ( pInputSystem && pInputSystem->IsSteamInputActive() ) ? 1 : 0 );
	if ( pInputSystem && pSteamInput )
	{
		int nControllers = pInputSystem->GetNumSteamControllersConnected();
		Msg( "devices: %d, active: %d\n", nControllers, pInputSystem->GetLastActiveController() );
		for ( int i = 0; i < nControllers; i++ )
		{
			InputHandle_t hController = pInputSystem->GetSteamControllerHandle( i );
			Msg( "controller %d: handle %llu, input type %d, menu_select origin %d (this SDK knows origins below %d)\n",
				i, hController, hController ? pSteamInput->GetInputTypeForHandle( hController ) : -1,
				pInputSystem->GetSteamInputActionOrigin( i, "menu_select", false ), k_EInputActionOrigin_Count );
		}
	}
	Msg( "ui controller type: '%s'\n", g_pProxyUIEngineClient->GetControllerType() );
}

struct SaveFileHeader_t
{
	char id[4];
	int version;
	int nBytesData;
	int nSymbols;
	int nBytesSymbols;
};

void ProxyUIEngineClient::GetAvailableMultiplayerModels( int *pCount, ProxyUIMultiplayerModel *pModels )
{
	CUtlVector< ProxyUIMultiplayerModel > models;
	KeyValues *pManifest = ProxyUI_GetCharacterManifest();
	if ( pManifest )
	{
		for ( KeyValues *pCharacter = pManifest->GetFirstTrueSubKey(); pCharacter; pCharacter = pCharacter->GetNextTrueSubKey() )
		{
			ProxyUIMultiplayerModel model;
			V_strncpy( model.name, pCharacter->GetString( "label", "ERROR STRING" ), sizeof( model.name ) );
			V_strncpy( model.model, pCharacter->GetName(), sizeof( model.model ) );
			model.skins = pModels ? ProxyUI_GetCharacterSkinCount( pCharacter ) : 1;
			models.AddToTail( model );
		}
	}

	if ( pCount )
		*pCount = models.Count();
	if ( pModels )
		memcpy( pModels, models.Base(), models.Count() * sizeof( ProxyUIMultiplayerModel ) );
}

#if defined( OSX )
// The UI asks for the save list twice per menu open (the count, then the entries), and each call would read every save's
// header: with 96 saves, 192 opens and 576 reads, 6.5 s of seeks on a slow disk whose files are not in the file cache.
// An entry is reused while its file's name, time and size are unchanged.
static CThreadFastMutex s_SaveEntriesMutex_OSX;
static CUtlVector< ProxyUISaveEntry > s_SaveEntries_OSX;
static bool ListSaveEntriesCached_OSX( const char *pFileName, unsigned int nTime, unsigned int nSize, ProxyUISaveEntry *pOut )
{
	AUTO_LOCK( s_SaveEntriesMutex_OSX );
	FOR_EACH_VEC( s_SaveEntries_OSX, i )
	{
		const ProxyUISaveEntry &entry = s_SaveEntries_OSX[i];
		if ( !V_strcmp( entry.fileName, pFileName ) )
		{
			if ( entry.dateCreated != nTime || entry.fileSize != nSize )
				return false;
			*pOut = entry;
			return true;
		}
	}
	return false;
}
static void ListSaveEntriesRemember_OSX( const ProxyUISaveEntry &save )
{
	AUTO_LOCK( s_SaveEntriesMutex_OSX );
	FOR_EACH_VEC( s_SaveEntries_OSX, i )
	{
		if ( !V_strcmp( s_SaveEntries_OSX[i].fileName, save.fileName ) )
		{
			s_SaveEntries_OSX[i] = save;
			return;
		}
	}
	s_SaveEntries_OSX.AddToTail( save );
}
#endif
#line 1487
void ProxyUIEngineClient::ListSaveEntries( int *pCount, ProxyUISaveEntry *pEntries )
{
	if ( !pCount )
		return;

	IFileSystem *pFileSystem = BMSGameUI()->GetFileSystem();
	CUtlVector< ProxyUISaveEntry > saves;
	FileFindHandle_t hFind = FILESYSTEM_INVALID_FIND_HANDLE;
	for ( const char *pFileName = pFileSystem->FindFirstEx( "save/*.sav", "MOD", &hFind );
		pFileName && hFind != FILESYSTEM_INVALID_FIND_HANDLE;
		pFileName = pFileSystem->FindNext( hFind ) )
	{
		if ( !V_strnicmp( pFileName, "__", 2 ) || !V_strnicmp( pFileName, "HLSave", 6 ) )
			continue;

		char szFileName[MAX_PATH];
		V_snprintf( szFileName, sizeof( szFileName ), "save/%s", pFileName );
#if defined( OSX )
		{
			ProxyUISaveEntry cached_OSX;
			if ( ListSaveEntriesCached_OSX( pFileName, (unsigned int)pFileSystem->GetFileTime( szFileName, "MOD" ),
										   pFileSystem->Size( szFileName, "MOD" ), &cached_OSX ) )
			{
				saves.AddToTail( cached_OSX );
				continue;
			}
		}
#endif
#line 1504
		FileHandle_t hFile = pFileSystem->Open( szFileName, "rb", "MOD" );
		if ( !hFile )
			continue;

		SaveFileHeader_t header;
		if ( pFileSystem->Read( &header, sizeof( header ), hFile ) == (int)sizeof( header ) &&
			header.version == 0x766 && !V_strncmp( header.id, "JSAV", 4 ) &&
			header.nBytesSymbols > 0 && header.nBytesData > 0 && header.nSymbols > 0 )
		{
			CUtlBuffer symbols;
			symbols.EnsureCapacity( header.nBytesSymbols );
			symbols.SeekPut( CUtlBuffer::SEEK_HEAD, pFileSystem->Read( symbols.Base(), header.nBytesSymbols, hFile ) );

			CUtlBuffer data;
			data.EnsureCapacity( header.nBytesData );
			data.SeekPut( CUtlBuffer::SEEK_HEAD, pFileSystem->Read( data.Base(), header.nBytesData, hFile ) );

			CUtlVector< const char * > tokens;
#ifdef _MSC_VER
			tokens.SetCount( header.nSymbols );
#else
			tokens.AddMultipleToTail( header.nSymbols );
#endif
			int nBytesSymbolsRead = symbols.TellPut();
			int nOffset = 0;
			bool bSymbolsValid = true;
			for ( int i = 0; i < tokens.Count(); i++ )
			{
				if ( nOffset >= nBytesSymbolsRead )
				{
					bSymbolsValid = false;
					break;
				}
				const char *pToken = (const char *)symbols.Base() + nOffset;
				const char *pEnd = (const char *)memchr( pToken, '\0', nBytesSymbolsRead - nOffset );
				if ( !pEnd )
				{
					bSymbolsValid = false;
					break;
				}
				nOffset += (int)( pEnd - pToken ) + 1;
				tokens[i] = pToken;
			}

			short nHeaderToken = -1;
			if ( bSymbolsValid && data.GetBytesRemaining() >= 4 )
			{
				data.GetShort();
				nHeaderToken = data.GetShort();
			}
			if ( nHeaderToken >= 0 && nHeaderToken < tokens.Count() && !V_stricmp( tokens[nHeaderToken], "GameHeader" ) && data.GetBytesRemaining() >= 4 )
			{
				ProxyUISaveEntry save = {};
				V_strncpy( save.fileName, pFileName, sizeof( save.fileName ) );
				save.dateCreated = pFileSystem->GetFileTime( szFileName, "MOD" );
				save.fileSize = pFileSystem->Size( hFile );

				int nFields = data.GetInt();
				for ( int i = 0; i < nFields && data.GetBytesRemaining() >= 4; i++ )
				{
					short nFieldSize = data.GetShort();
					short nFieldToken = data.GetShort();
					if ( nFieldSize < 0 || nFieldSize > data.GetBytesRemaining() || nFieldToken < 0 || nFieldToken >= tokens.Count() )
						break;
					const char *pFieldName = tokens[nFieldToken];
					if ( !V_stricmp( pFieldName, "comment" ) )
					{
						char szValue[4096];
						int nFieldEnd = data.TellGet() + nFieldSize;
						data.GetStringManualCharCount( szValue, Min( (size_t)nFieldSize, sizeof( szValue ) ) );
						data.SeekGet( CUtlBuffer::SEEK_HEAD, nFieldEnd );
						V_strncpy( save.comment, szValue, sizeof( save.comment ) );
						int nMinutes = 0, nSeconds = 0;
						if ( sscanf( szValue, "%127s %d:%d", save.chapter, &nMinutes, &nSeconds ) == 3 )
						{
							save.elapsedSeconds = nMinutes * 60 + nSeconds;
						}
					}
					else if ( !V_stricmp( pFieldName, "mapName" ) )
					{
						char szValue[4096];
						int nFieldEnd = data.TellGet() + nFieldSize;
						data.GetStringManualCharCount( szValue, Min( (size_t)nFieldSize, sizeof( szValue ) ) );
						data.SeekGet( CUtlBuffer::SEEK_HEAD, nFieldEnd );
						V_strncpy( save.map, szValue, sizeof( save.map ) );
					}
					else if ( !V_stricmp( pFieldName, "skillLevel" ) && nFieldSize == 4 )
					{
						save.skillLevel = data.GetInt();
					}
					else if ( !V_stricmp( pFieldName, "skillPuzzleLevel" ) && nFieldSize == 4 )
					{
						save.skillPuzzleLevel = data.GetInt();
					}
					else
					{
						data.SeekGet( CUtlBuffer::SEEK_CURRENT, nFieldSize );
					}
				}
				saves.AddToTail( save );
#if defined( OSX )
				ListSaveEntriesRemember_OSX( save );
#endif
#line 1578
			}
		}
		pFileSystem->Close( hFile );
	}

	if ( hFind != FILESYSTEM_INVALID_FIND_HANDLE )
		pFileSystem->FindClose( hFind );

	int nCount = saves.Count();
	if ( pEntries )
	{
		nCount = Min( Max( *pCount, 0 ), saves.Count() );
		if ( nCount > 0 )
			memcpy( pEntries, saves.Base(), nCount * sizeof( ProxyUISaveEntry ) );
		*pCount = nCount;
	}
	else
		*pCount = nCount;
}

class IWorkshop
{
public:
	virtual void GetSubscribedAddons( CUtlVector< SteamUGCDetails_t > &addons ) = 0;
};

static bool HasVPKFiles( IFileSystem *pFileSystem, const char *pszDirectory )
{
	char szWildCard[MAX_PATH];
	V_ComposeFileName( pszDirectory, "*.vpk", szWildCard, sizeof( szWildCard ) );
	FileFindHandle_t hFind = FILESYSTEM_INVALID_FIND_HANDLE;
	const char *pFileName = pFileSystem->FindFirst( szWildCard, &hFind );
	if ( hFind != FILESYSTEM_INVALID_FIND_HANDLE )
		pFileSystem->FindClose( hFind );
	return pFileName != NULL;
}

static bool IsWorkshopItemMounted( PublishedFileId_t nPublishedFileId )
{
	ISteamUGC *pSteamUGC = SteamUGC();
	if ( !pSteamUGC )
		return false;

	uint32 nState = pSteamUGC->GetItemState( nPublishedFileId );
	if ( !( nState & k_EItemStateInstalled ) )
		return false;

	uint64 nSizeOnDisk = 0;
	char szFolder[MAX_PATH];
	uint32 nTimeStamp = 0;
	if ( !pSteamUGC->GetItemInstallInfo( nPublishedFileId, &nSizeOnDisk, szFolder, sizeof( szFolder ), &nTimeStamp ) )
		return false;

	IFileSystem *pFileSystem = BMSGameUI()->GetFileSystem();
	char szGameName[MAX_PATH];
	V_FileBase( engine->GetGameDirectory(), szGameName, sizeof( szGameName ) );
	bool bIsBaseGame = !V_stricmp( szGameName, "bms" );
#ifdef _MSC_VER
	if ( pFileSystem->IsDirectory( szFolder ) )
	{
		char szGameDirectory[MAX_PATH];
		V_ComposeFileName( szFolder, szGameName, szGameDirectory, sizeof( szGameDirectory ) );
		char szAddonInfo[MAX_PATH];
		V_ComposeFileName( szFolder, "addoninfo.txt", szAddonInfo, sizeof( szAddonInfo ) );
		if ( pFileSystem->FileExists( szAddonInfo ) )
		{
			bool bMounted = false;
			KeyValues *pAddonInfo = new KeyValues( "AddonInfo" );
			if ( pAddonInfo->LoadFromFile( pFileSystem, szAddonInfo ) )
			{
				for ( KeyValues *pKey = pAddonInfo->GetFirstSubKey(); pKey; pKey = pKey->GetNextKey() )
				{
					const char *pszDirectory = pKey->GetString( szGameName, NULL );
					int nLength;
					bool bValid = pszDirectory &&
						( nLength = V_strlen( pszDirectory ) ) > 0 &&
						pszDirectory[0] != '.' &&
						!V_strnchr( pszDirectory, '\\', nLength ) &&
						!V_strnchr( pszDirectory, '/', nLength ) &&
						!V_strnchr( pszDirectory, ':', nLength ) &&
						( V_strlen( szFolder ) + nLength + 2 <= MAX_PATH );
					if ( bValid )
					{
						char szDirectory[MAX_PATH];
						V_ComposeFileName( szFolder, pszDirectory, szDirectory, sizeof( szDirectory ) );
						if ( pFileSystem->IsDirectory( szDirectory ) )
							bMounted = HasVPKFiles( pFileSystem, szDirectory ) || bMounted;
					}
				}
			}
			pAddonInfo->deleteThis();
			return bMounted;
		}

		if ( pFileSystem->IsDirectory( szGameDirectory ) )
		{
			char szGameInfo[MAX_PATH];
			V_ComposeFileName( szGameDirectory, "gameinfo.txt", szGameInfo, sizeof( szGameInfo ) );
			if ( pFileSystem->FileExists( szGameInfo ) )
				return false;
			return HasVPKFiles( pFileSystem, szGameDirectory );
		}

		if ( bIsBaseGame )
			return HasVPKFiles( pFileSystem, szFolder );
	}
	else if ( bIsBaseGame && ( nState & k_EItemStateLegacyItem ) )
	{
		if ( pFileSystem->FileExists( szFolder ) )
			return true;
	}
#else
	if ( pFileSystem->IsDirectory( szFolder ) )
	{
		char szGameDirectory[MAX_PATH];
		V_ComposeFileName( szFolder, szGameName, szGameDirectory, sizeof( szGameDirectory ) );
		char szAddonInfo[MAX_PATH];
		V_ComposeFileName( szFolder, "addoninfo.txt", szAddonInfo, sizeof( szAddonInfo ) );
		if ( pFileSystem->FileExists( szAddonInfo ) )
		{
			bool bMounted = false;
			KeyValues *pAddonInfo = new KeyValues( "AddonInfo" );
			if ( pAddonInfo->LoadFromFile( pFileSystem, szAddonInfo ) )
			{
				for ( KeyValues *pKey = pAddonInfo->GetFirstSubKey(); pKey; pKey = pKey->GetNextKey() )
				{
					const char *pszDirectory = pKey->GetString( szGameName, NULL );
					int nLength;
					if ( pszDirectory &&
						( nLength = V_strlen( pszDirectory ) ) > 0 &&
						pszDirectory[0] != '.' &&
						!V_strnchr( pszDirectory, '\\', nLength ) &&
						!V_strnchr( pszDirectory, '/', nLength ) &&
						!V_strnchr( pszDirectory, ':', nLength ) &&
						( V_strlen( szFolder ) + nLength + 2 <= MAX_PATH ) )
					{
						char szDirectory[MAX_PATH];
						V_ComposeFileName( szFolder, pszDirectory, szDirectory, sizeof( szDirectory ) );
						if ( pFileSystem->IsDirectory( szDirectory ) )
							bMounted |= HasVPKFiles( pFileSystem, szDirectory );
					}
				}
			}
			pAddonInfo->deleteThis();
			return bMounted;
		}
		else if ( pFileSystem->IsDirectory( szGameDirectory ) )
		{
			char szGameInfo[MAX_PATH];
			V_ComposeFileName( szGameDirectory, "gameinfo.txt", szGameInfo, sizeof( szGameInfo ) );
			if ( pFileSystem->FileExists( szGameInfo ) )
				return false;
			return HasVPKFiles( pFileSystem, szGameDirectory );
		}
		else if ( bIsBaseGame )
		{
			return HasVPKFiles( pFileSystem, szFolder );
		}
	}
	else if ( bIsBaseGame && ( nState & k_EItemStateLegacyItem ) )
	{
		if ( pFileSystem->FileExists( szFolder ) )
			return true;
	}
#endif

	return false;
}

void ProxyUIEngineClient::ListWorkshopItems( int *pCount, ProxyUIWorkshopItem *pItems )
{
	CUtlVector< SteamUGCDetails_t > addons;
	IWorkshop *pWorkshop = BMSGameUI()->GetEngine()->GetWorkshop();
	if ( pWorkshop )
		pWorkshop->GetSubscribedAddons( addons );

	if ( !pItems )
	{
		*pCount = addons.Count();
		return;
	}

	int nCount = Min( *pCount, addons.Count() );
	*pCount = nCount;
	for ( int i = 0; i < nCount; i++ )
	{
		ProxyUIWorkshopItem *pItem = &pItems[i];
		memset( pItem, 0, sizeof( *pItem ) );
		pItem->id = addons[i].m_nPublishedFileId;
		V_strncpy( pItem->title, addons[i].m_rgchTitle, sizeof( pItem->title ) );
		pItem->isMounted = IsWorkshopItemMounted( addons[i].m_nPublishedFileId );
	}
}

static void RemoveFavoriteServers( uint32 unIP, uint16 usConnectionPort, uint32 unFlags )
{
	ISteamMatchmaking *pMatchmaking = steamapicontext ? steamapicontext->SteamMatchmaking() : NULL;
	if ( !pMatchmaking )
		return;

	for ( int i = pMatchmaking->GetFavoriteGameCount() - 1; i >= 0; i-- )
	{
		AppId_t nAppID;
		uint32 nIP;
		uint16 nConnPort;
		uint16 nQueryPort;
		uint32 unFavoriteFlags;
		uint32 rTime32LastPlayedOnServer;
		if ( !pMatchmaking->GetFavoriteGame( i, &nAppID, &nIP, &nConnPort, &nQueryPort, &unFavoriteFlags, &rTime32LastPlayedOnServer ) )
			continue;

#ifdef _MSC_VER
		if ( nIP != unIP || nConnPort != usConnectionPort || !( unFavoriteFlags & unFlags ) )
			continue;

		if ( !IsServerForThisApp( nAppID ) )
			continue;

		pMatchmaking->RemoveFavoriteGame( nAppID, nIP, nConnPort, nQueryPort, unFlags );
#else
		if ( nIP == unIP && nConnPort == usConnectionPort && ( unFavoriteFlags & unFlags ) && IsServerForThisApp( nAppID ) )
			pMatchmaking->RemoveFavoriteGame( nAppID, nIP, nConnPort, nQueryPort, unFlags );
#endif
	}
	s_bServerHistoryChanged = true;
}

static bool ParseServerAddress( const char *pszAddress, uint32 &unIP, uint16 &usPort )
{
	netadr_t adr;
	if ( !pszAddress || !adr.SetFromString( pszAddress ) || !adr.GetIPHostByteOrder() || !adr.GetPort() )
		return false;
	unIP = adr.GetIPHostByteOrder();
	usPort = adr.GetPort();
	return true;
}

static void JoinTeam( int nTeam )
{
	BMSGameUI()->GetEngine()->ClientCmd( CFmtStr( "jointeam %d", nTeam ) );
	if ( nTeam == TEAM_SPECTATOR && gViewPortInterface )
		gViewPortInterface->ShowPanel( PANEL_SPECGUI, true );
}

static void HandleOnScreenKeyboardRequested( KeyValues *pMessageKV );

#ifdef _MSC_VER
static NOINLINE void SetServerFavorite( const char *pszAddress, int nQueryPort, bool bIsFavorite )
{
	ISteamMatchmaking *pMatchmaking = steamapicontext ? steamapicontext->SteamMatchmaking() : NULL;
	uint32 unIP;
	uint16 usPort;
	if ( pMatchmaking && ParseServerAddress( pszAddress, unIP, usPort ) )
	{
		if ( !bIsFavorite )
		{
			RemoveFavoriteServers( unIP, usPort, k_unFavoriteFlagFavorite );
		}
		else
		{
			uint16 usQueryPort = ( nQueryPort > 0 && nQueryPort <= 65535 ) ? nQueryPort : usPort;
#ifdef _MSC_VER
			int64 tNow = _time64( NULL );
#else
			int64 tNow = time( NULL );
#endif
			pMatchmaking->AddFavoriteGame( GetSteamAppID(), unIP, usPort, usQueryPort, k_unFavoriteFlagFavorite, tNow );
			s_bServerHistoryChanged = true;
		}
	}
}

static NOINLINE void HandleControllerBindingsRequested( KeyValues *pCommands )
{
	s_ControllerBindingCommands.Purge();
	if ( pCommands )
	{
		for ( KeyValues *pCommand = pCommands->GetFirstValue(); pCommand; pCommand = pCommand->GetNextValue() )
		{
			const char *pszCommand = pCommand->GetString();
			if ( *pszCommand )
				s_ControllerBindingCommands.AddToTail( CUtlString( pszCommand ) );
		}
	}
	s_bControllerBindingsRequested = s_ControllerBindingCommands.Count() > 0;
	s_ControllerBindings.Clear();
}
#endif

void ProxyUIEngineClient::SendMessage( const char *pMessage )
{
	KeyValues *pMessageKV = ProxyUI_ParseMessage( pMessage );
	if ( !pMessageKV )
	{
		DevWarning( "UI message is not a JSON object: %s\n", pMessage ? pMessage : "(null)" );
		return;
	}

	const char *pszId = pMessageKV->GetString( "id", "" );
#ifdef _MSC_VER
	if ( !strcmp( pszId, "joinTeam" ) )
	{
		if ( pMessageKV->FindKey( "team" ) )
			JoinTeam( pMessageKV->GetInt( "team" ) );
		pMessageKV->deleteThis();
		return;
	}
	if ( !strcmp( pszId, "teamStateRequested" ) )
	{
		s_bTeamStateRequested = true;
		pMessageKV->deleteThis();
		return;
	}
	if ( !strcmp( pszId, "favoriteServersRequested" ) )
	{
		s_bServerHistoryChanged = true;
		pMessageKV->deleteThis();
		return;
	}
	if ( !V_strcmp( pszId, "setServerFavorite" ) )
	{
		SetServerFavorite( pMessageKV->GetString( "address", NULL ), pMessageKV->GetInt( "queryPort" ), pMessageKV->GetBool( "isFavorite" ) );
		pMessageKV->deleteThis();
		return;
	}
	if ( !V_strcmp( pszId, "removeServerHistory" ) )
	{
		const char *pszAddress = pMessageKV->GetString( "address", NULL );
		uint32 unIP;
		uint16 usPort;
		if ( ParseServerAddress( pszAddress, unIP, usPort ) )
			RemoveFavoriteServers( unIP, usPort, k_unFavoriteFlagHistory );
		pMessageKV->deleteThis();
		return;
	}
	if ( !V_strcmp( pszId, "controllerBindingsRequested" ) )
	{
		HandleControllerBindingsRequested( pMessageKV->FindKey( "commands" ) );
		pMessageKV->deleteThis();
		return;
	}
	if ( !V_strcmp( pszId, "onScreenKeyboardRequested" ) )
	{
		HandleOnScreenKeyboardRequested( pMessageKV );
		pMessageKV->deleteThis();
		return;
	}
	if ( !V_strcmp( pszId, "setBackgroundBlur" ) )
	{
		GetProxyUIRootPanel()->SetBackgroundBlur( pMessageKV->GetBool( "isEnabled" ) );
		pMessageKV->deleteThis();
		return;
	}
	if ( !V_strcmp( pszId, "setCharacterPreviewOpacity" ) )
	{
		GetProxyUIRootPanel()->SetCharacterPreviewOpacity( pMessageKV->GetFloat( "opacity", 1.0f ) );
		pMessageKV->deleteThis();
		return;
	}

	DevMsg( 2, "Unknown UI message \"%s\"\n", pszId );
#else
	if ( !strcmp( pszId, "joinTeam" ) )
	{
		if ( pMessageKV->FindKey( "team" ) )
			JoinTeam( pMessageKV->GetInt( "team" ) );
	}
	else if ( !strcmp( pszId, "teamStateRequested" ) )
	{
		s_bTeamStateRequested = true;
	}
	else if ( !strcmp( pszId, "favoriteServersRequested" ) )
	{
		s_bServerHistoryChanged = true;
	}
	else if ( !strcmp( pszId, "setServerFavorite" ) )
	{
		bool bIsFavorite = pMessageKV->GetBool( "isFavorite" );
		int nQueryPort = pMessageKV->GetInt( "queryPort" );
		const char *pszAddress = pMessageKV->GetString( "address", NULL );
		ISteamMatchmaking *pMatchmaking = steamapicontext ? steamapicontext->SteamMatchmaking() : NULL;
		uint32 unIP;
		uint16 usPort;
		if ( pMatchmaking && ParseServerAddress( pszAddress, unIP, usPort ) )
		{
			if ( bIsFavorite )
			{
				uint16 usQueryPort = ( nQueryPort > 0 && nQueryPort <= 65535 ) ? nQueryPort : usPort;
				pMatchmaking->AddFavoriteGame( GetSteamAppID(), unIP, usPort, usQueryPort, k_unFavoriteFlagFavorite, time( NULL ) );
				s_bServerHistoryChanged = true;
			}
			else
			{
				RemoveFavoriteServers( unIP, usPort, k_unFavoriteFlagFavorite );
			}
		}
	}
	else if ( !strcmp( pszId, "removeServerHistory" ) )
	{
		const char *pszAddress = pMessageKV->GetString( "address", NULL );
		uint32 unIP;
		uint16 usPort;
		if ( ParseServerAddress( pszAddress, unIP, usPort ) )
			RemoveFavoriteServers( unIP, usPort, k_unFavoriteFlagHistory );
	}
	else if ( !strcmp( pszId, "controllerBindingsRequested" ) )
	{
		KeyValues *pCommands = pMessageKV->FindKey( "commands" );
		s_ControllerBindingCommands.Purge();
		if ( pCommands )
		{
			for ( KeyValues *pCommand = pCommands->GetFirstValue(); pCommand; pCommand = pCommand->GetNextValue() )
			{
				const char *pszCommand = pCommand->GetString();
				if ( *pszCommand )
					s_ControllerBindingCommands.AddToTail( CUtlString( pszCommand ) );
			}
		}
		s_bControllerBindingsRequested = s_ControllerBindingCommands.Count() > 0;
		s_ControllerBindings.Clear();
	}
	else if ( !strcmp( pszId, "onScreenKeyboardRequested" ) )
	{
		HandleOnScreenKeyboardRequested( pMessageKV );
	}
	else if ( !strcmp( pszId, "setBackgroundBlur" ) )
	{
		GetProxyUIRootPanel()->SetBackgroundBlur( pMessageKV->GetBool( "isEnabled" ) );
	}
	else if ( !strcmp( pszId, "setCharacterPreviewOpacity" ) )
	{
		GetProxyUIRootPanel()->SetCharacterPreviewOpacity( pMessageKV->GetFloat( "opacity", 1.0f ) );
	}
	else
	{
		DevMsg( 2, "Unknown UI message \"%s\"\n", pszId );
	}
#endif
	pMessageKV->deleteThis();
}

static void HandleOnScreenKeyboardRequested( KeyValues *pMessageKV )
{
	ISteamUtils *pSteamUtils = BMSGameUI()->GetSteamUtils();
	if ( pSteamUtils && ( pSteamUtils->IsSteamRunningOnSteamDeck() ||
		( pSteamUtils->IsSteamInBigPictureMode() && pMessageKV->GetBool( "isControllerUsed" ) ) ) )
	{
		EFloatingGamepadTextInputMode eMode = k_EFloatingGamepadTextInputModeModeSingleLine;
		const char *pszMode = pMessageKV->GetString( "mode", "" );
		if ( !V_strcmp( pszMode, "multipleLines" ) )
			eMode = k_EFloatingGamepadTextInputModeModeMultipleLines;
		else if ( !V_strcmp( pszMode, "email" ) )
			eMode = k_EFloatingGamepadTextInputModeModeEmail;
		else if ( !V_strcmp( pszMode, "numeric" ) )
			eMode = k_EFloatingGamepadTextInputModeModeNumeric;
		if ( !pSteamUtils->ShowFloatingGamepadTextInput( eMode, pMessageKV->GetInt( "x" ), pMessageKV->GetInt( "y" ), pMessageKV->GetInt( "width" ), pMessageKV->GetInt( "height" ) ) )
		{
			DevMsg( "Steam's on-screen keyboard did not open.\n" );
			return;
		}
		BMSGameUI()->ReleaseHeldKeys();
	}
}

void ProxyUIEngineClient::WriteHostMultiplayerSettings()
{
	CUtlVector< char * > cvars;
	CUtlBuffer buf( 0, 0, CUtlBuffer::TEXT_BUFFER );
	IFileSystem *pFileSystem = BMSGameUI()->GetFileSystem();
	cvars.AddToTail( "hostname" );
	cvars.AddToTail( "mp_timelimit" );
	cvars.AddToTail( "mp_fraglimit" );
	cvars.AddToTail( "mp_teamplay" );
	cvars.AddToTail( "mp_forcerespawn" );
	for ( int i = 0; i < cvars.Count(); i++ )
	{
		ConVar *pVar = BMSGameUI()->GetCvar()->FindVar( cvars[i] );
		buf.Printf( "%s %s\n", pVar->GetName(), pVar->GetString() );
	}

	char szFileName[MAX_PATH];
	V_snprintf( szFileName, sizeof( szFileName ), "cfg/%s", "server.cfg" );
	if ( pFileSystem->FileExists( szFileName, "MOD" ) && !pFileSystem->IsFileWritable( szFileName, "MOD" ) )
	{
		ConMsg( "Config file %s is read-only!!\n", szFileName );
		return;
	}

	char *pBuffer = new char[ buf.TellMaxPut() ];
	memcpy( pBuffer, buf.Base(), buf.TellMaxPut() );
	pFileSystem->AsyncWrite( szFileName, pBuffer, buf.TellMaxPut(), true );
}

#ifdef _MSC_VER
static bool AreSamePaths( const char *pszPathA, const char *pszPathB )
{
	char szAbsoluteA[MAX_PATH];
	V_MakeAbsolutePath( szAbsoluteA, sizeof( szAbsoluteA ), pszPathA );
	char szAbsoluteB[MAX_PATH];
	V_MakeAbsolutePath( szAbsoluteB, sizeof( szAbsoluteB ), pszPathB );
	V_StripTrailingSlash( szAbsoluteA );
	V_StripTrailingSlash( szAbsoluteB );
	return V_stricmp( szAbsoluteA, szAbsoluteB ) == 0;
}
#endif

static void AddModEntries( IFileSystem *pFileSystem, const char *pszDirectory, PublishedFileId_t nWorkshopId, const char *pszGameDirectory, CUtlVector< ProxyUIModEntry > &mods )
{
	if ( !pFileSystem->IsDirectory( pszDirectory ) )
		return;

	char szWildCard[MAX_PATH];
	V_ComposeFileName( pszDirectory, "*", szWildCard, sizeof( szWildCard ) );
	FileFindHandle_t hFind = FILESYSTEM_INVALID_FIND_HANDLE;
#ifdef _MSC_VER
	const char *pszName = pFileSystem->FindFirst( szWildCard, &hFind );
	if ( pszName )
	{
		do
		{
			bool bIsDirectory = pFileSystem->FindIsDirectory( hFind );
			bool bIsSubDir = strcmp( pszName, "." ) != 0 && strcmp( pszName, ".." ) != 0;
			if ( !bIsDirectory || !bIsSubDir )
				continue;

			if ( V_strlen( pszDirectory ) + V_strlen( pszName ) + 2 >= MAX_PATH )
				continue;

			char szModDirectory[MAX_PATH];
			V_ComposeFileName( pszDirectory, pszName, szModDirectory, sizeof( szModDirectory ) );
			if ( V_strlen( szModDirectory ) + 14 > sizeof( szModDirectory ) )
				continue;

			char szGameInfo[MAX_PATH];
			V_ComposeFileName( szModDirectory, "gameinfo.txt", szGameInfo, sizeof( szGameInfo ) );
			if ( !pFileSystem->FileExists( szGameInfo ) )
				continue;

			KeyValues *pGameInfo = new KeyValues( "GameInfo" );
			if ( pGameInfo->LoadFromFile( pFileSystem, szGameInfo ) )
			{
				ProxyUIModEntry entry;
				memset( &entry, 0, sizeof( entry ) );
				entry.workshopId = nWorkshopId;
				entry.isLocal = ( nWorkshopId == 0 );
				entry.isActive = AreSamePaths( szModDirectory, pszGameDirectory );

				V_strncpy( entry.gameDirectory, szModDirectory, sizeof( entry.gameDirectory ) );
				const char *pszTitle = pGameInfo->GetString( "game", pszName );
				V_strncpy( entry.title, pszTitle, sizeof( entry.title ) );
				const char *pszDeveloper = pGameInfo->GetString( "developer", "" );
				V_strncpy( entry.developer, pszDeveloper, sizeof( entry.developer ) );
				mods.AddToTail( entry );
			}
			pGameInfo->deleteThis();
		} while ( ( pszName = pFileSystem->FindNext( hFind ) ) != NULL );
	}
#else
	for ( const char *pszName = pFileSystem->FindFirst( szWildCard, &hFind ); pszName; pszName = pFileSystem->FindNext( hFind ) )
	{
		bool bIsDirectory = pFileSystem->FindIsDirectory( hFind );
		if ( !strcmp( pszName, "." ) || !strcmp( pszName, ".." ) || !bIsDirectory )
			continue;

		if ( V_strlen( pszDirectory ) + V_strlen( pszName ) + 2 >= MAX_PATH )
			continue;

		char szModDirectory[MAX_PATH];
		V_ComposeFileName( pszDirectory, pszName, szModDirectory, sizeof( szModDirectory ) );
		if ( V_strlen( szModDirectory ) + 14 > sizeof( szModDirectory ) )
			continue;

		char szGameInfo[MAX_PATH];
		V_ComposeFileName( szModDirectory, "gameinfo.txt", szGameInfo, sizeof( szGameInfo ) );
		if ( !pFileSystem->FileExists( szGameInfo ) )
			continue;

		KeyValues *pGameInfo = new KeyValues( "GameInfo" );
		if ( pGameInfo->LoadFromFile( pFileSystem, szGameInfo ) )
		{
			ProxyUIModEntry entry;
			memset( &entry, 0, sizeof( entry ) );
			entry.workshopId = nWorkshopId;
			entry.isLocal = ( nWorkshopId == 0 );

			char szAbsoluteModDirectory[MAX_PATH];
			V_MakeAbsolutePath( szAbsoluteModDirectory, sizeof( szAbsoluteModDirectory ), szModDirectory );
			char szAbsoluteGameDirectory[MAX_PATH];
			V_MakeAbsolutePath( szAbsoluteGameDirectory, sizeof( szAbsoluteGameDirectory ), pszGameDirectory );
			V_StripTrailingSlash( szAbsoluteModDirectory );
			V_StripTrailingSlash( szAbsoluteGameDirectory );
			entry.isActive = !strcmp( szAbsoluteModDirectory, szAbsoluteGameDirectory );

			V_strncpy( entry.gameDirectory, szModDirectory, sizeof( entry.gameDirectory ) );
			V_strncpy( entry.title, pGameInfo->GetString( "game", pszName ), sizeof( entry.title ) );
			V_strncpy( entry.developer, pGameInfo->GetString( "developer", "" ), sizeof( entry.developer ) );
			mods.AddToTail( entry );
		}
		pGameInfo->deleteThis();
	}
#endif

	if ( hFind != FILESYSTEM_INVALID_FIND_HANDLE )
		pFileSystem->FindClose( hFind );
}

void ProxyUIEngineClient::ListModEntries( int *pCount, ProxyUIModEntry *pEntries )
{
	if ( !pCount )
		return;

	CUtlVector< ProxyUIModEntry > mods;
	IFileSystem *pFileSystem = BMSGameUI()->GetFileSystem();
	IVEngineClient *pEngine = BMSGameUI()->GetEngine();

	char szGameDirectory[MAX_PATH];
	V_MakeAbsolutePath( szGameDirectory, sizeof( szGameDirectory ), pEngine->GetGameDirectory() );
	char szBaseDirectory[MAX_PATH] = {};
	V_MakeAbsolutePath( szBaseDirectory, sizeof( szBaseDirectory ), pEngine->GetBaseDirectory() );
	AddModEntries( pFileSystem, szBaseDirectory, 0, szGameDirectory, mods );

	ISteamUGC *pSteamUGC = SteamUGC();
	if ( pSteamUGC )
	{
		uint32 nItems = pSteamUGC->GetNumSubscribedItems();
		if ( nItems )
		{
			CUtlVector< PublishedFileId_t > items;
#ifdef _MSC_VER
			items.SetCountNonDestructively( nItems );
#else
			items.SetCount( nItems );
#endif
			nItems = pSteamUGC->GetSubscribedItems( items.Base(), nItems );
			for ( uint32 i = 0; i < nItems; i++ )
			{
				PublishedFileId_t nPublishedFileId = items[i];
				if ( !( pSteamUGC->GetItemState( nPublishedFileId ) & k_EItemStateInstalled ) )
					continue;

				uint64 nSizeOnDisk = 0;
				char szFolder[MAX_PATH];
				uint32 nTimeStamp = 0;
				if ( !pSteamUGC->GetItemInstallInfo( nPublishedFileId, &nSizeOnDisk, szFolder, sizeof( szFolder ), &nTimeStamp ) )
					continue;

				if ( !pFileSystem->IsDirectory( szFolder ) )
					continue;

				AddModEntries( pFileSystem, szFolder, nPublishedFileId, szGameDirectory, mods );
			}
		}
	}

	if ( !pEntries )
	{
		*pCount = mods.Count();
		return;
	}

	int nCount = Min( *pCount, mods.Count() );
	for ( int i = 0; i < nCount; i++ )
		pEntries[i] = mods[i];
	*pCount = nCount;
}

ProxyUIUInt64 ProxyUIEngineClient::GetWorkshopItemIdForFile( const char *pFileName, const char *pPathID )
{
	ISteamUGC *pSteamUGC = SteamUGC();
	if ( !pSteamUGC )
		return 0;

	char szFullPath[MAX_PATH * 2];
	if ( !BMSGameUI()->GetFileSystem()->RelativePathToFullPath( pFileName, pPathID, szFullPath, sizeof( szFullPath ), FILTER_NONE, NULL ) )
		return 0;

	V_FixSlashes( szFullPath );

	CUtlVector< PublishedFileId_t > items;
	items.SetCount( pSteamUGC->GetNumSubscribedItems() );
	items.SetCountNonDestructively( pSteamUGC->GetSubscribedItems( items.Base(), items.Count() ) );
	for ( int i = 0; i < items.Count(); i++ )
	{
		uint64 nSizeOnDisk = 0;
		char szFolder[MAX_PATH];
		uint32 nTimeStamp = 0;
		if ( !pSteamUGC->GetItemInstallInfo( items[i], &nSizeOnDisk, szFolder, sizeof( szFolder ), &nTimeStamp ) )
			continue;

		V_FixSlashes( szFolder );
		V_AppendSlash( szFolder, sizeof( szFolder ) );
		if ( !V_strnicmp( szFullPath, szFolder, V_strlen( szFolder ) ) )
			return items[i];
	}
	return 0;
}
