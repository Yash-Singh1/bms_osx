//========= Copyright Crowbar Collective, All rights reserved. ============//
//
// Purpose: client side of Black Mesa's external (BlackMesaUI) menus: the GameUI011
//			replacement, the UI message builder and the root panel that hosts the UI.
//
//=============================================================================//

#ifndef BMS_PROXYUI_H
#define BMS_PROXYUI_H
#ifdef _WIN32
#pragma once
#endif

#include "GameUI/IGameUI.h"
#include "icvar.h"
#include "steam/steam_api.h"
#include "utlstring.h"
#include "utlvector.h"
#include "vgui_controls/Panel.h"
#include "../../blackmesaui/IProxyExternalUI.h"
#include "../../blackmesaui/IProxyUIEngineClient.h"

class IVEngineClient;
class IEngineSound;
class IInputSystem;
class IFileSystem;
class ILocalize;
class IEngineVGui;
class IAchievementMgr;
class CSysModule;
namespace vgui
{
	class IVGui;
	class ISurface;
	class IPanel;
	class IInput;
}

class ProxyGameUI;

struct ProxyGameUIData
{
	ProxyGameUIData( ProxyGameUI *pOwner );

	ProxyGameUI					*m_pOwner;
	float						m_flLastFrameTime;
	bool						m_bShouldUpdateProgressBar;
	bool						m_bRootPanelVisible;
	bool						m_bHandlesEscape;
	bool						m_bLevelLoading;
	bool						m_bTeamSelectionRequested;
	bool						m_bLevelLoadingFinishedPending;
	float						m_flLevelLoadingFinishedTime;
	int							m_nLeaveServerFrames;
	CUtlString					m_LeaveServerCommands;
	ICvar						*m_pCvar;
	IVEngineClient				*m_pEngine;
	IEngineSound				*m_pEngineSound;
	IInputSystem				*m_pInputSystem;
	IFileSystem					*m_pFileSystem;
	ILocalize					*m_pLocalize;
	IEngineVGui					*m_pEngineVGui;
	vgui::IVGui					*m_pVGui;
	vgui::ISurface				*m_pSurface;
	vgui::IPanel				*m_pPanel;
	vgui::IInput				*m_pInput;
	ISteamFriends				*m_pSteamFriends;
	ISteamMatchmakingServers	*m_pSteamMatchmakingServers;
	ISteamUtils					*m_pSteamUtils;
	IAchievementMgr				*m_pAchievementMgr;
	IProxyExternalUI			*m_pExternalUI;
	CSysModule					*m_pExternalUIModule;
	CreateInterfaceFn			m_ExternalUIFactory;
	CUtlVector< int >			m_AmbientSounds;
};

class ProxyGameUI : public IGameUI, public IConsoleDisplayFunc, public ISteamMatchmakingServerListResponse
{
public:
	ProxyGameUI();
	virtual ~ProxyGameUI();

	// IGameUI
	virtual void Initialize( CreateInterfaceFn appFactory );
	virtual void PostInit();
	virtual void Connect( CreateInterfaceFn gameFactory );
	virtual void Start();
	virtual void Shutdown();
	virtual void RunFrame();
	virtual void OnGameUIActivated();
	virtual void OnGameUIHidden();
	virtual void OLD_OnConnectToServer( const char *game, int IP, int port );
	virtual void OnDisconnectFromServer_OLD( uint8 eSteamLoginFailure, const char *username );
	virtual void OnLevelLoadingStarted( const char *levelName, bool bLocalServer, bool bShowProgressDialog );
	virtual void OnLevelLoadingFinished( bool bError, const char *failureReason, const char *extendedReason );
	virtual bool UpdateProgressBar( float progress, const char *statusText );
	virtual bool SetShowProgressText( bool show );
	virtual void ShowNewGameDialog( int chapter );
	virtual void SessionNotification( const int notification, const int param = 0 );
	virtual void SystemNotification( const int notification );
	virtual void ShowMessageDialog( const uint nType, vgui::Panel *pOwner );
	virtual void UpdatePlayerInfo( uint64 nPlayerId, const char *pName, int nTeam, byte cVoiceState, int nPlayersNeeded, bool bHost );
	virtual void SessionSearchResult( int searchIdx, void *pHostData, XSESSION_SEARCHRESULT *pResult, int ping );
	virtual void OnCreditsFinished( void );
	virtual void SetLoadingBackgroundDialog( vgui::VPANEL panel );
	virtual void BonusMapUnlock( const char *pchFileName = NULL, const char *pchMapName = NULL );
	virtual void BonusMapComplete( const char *pchFileName = NULL, const char *pchMapName = NULL );
	virtual void BonusMapChallengeUpdate( const char *pchFileName, const char *pchMapName, const char *pchChallengeName, int iBest );
	virtual void BonusMapChallengeNames( char *pchFileName, char *pchMapName, char *pchChallengeName );
	virtual void BonusMapChallengeObjectives( int &iBronze, int &iSilver, int &iGold );
	virtual void BonusMapDatabaseSave( void );
	virtual int BonusMapNumAdvancedCompleted( void );
	virtual void BonusMapNumMedals( int piNumMedals[ 3 ] );
	virtual void OnConnectToServer2( const char *game, int IP, int connectionPort, int queryPort );
	virtual bool ValidateStorageDevice( int *pStorageDeviceValidated );
	virtual void SetProgressOnStart();
	virtual void OnDisconnectFromServer( uint8 eSteamLoginFailure );
	virtual void OnConfirmQuit( void );
	virtual bool IsMainMenuVisible( void );
	virtual void SetMainMenuOverride( vgui::VPANEL panel );
	virtual void SendMainMenuCommand( const char *pszCommand );

	// IConsoleDisplayFunc
	virtual void ColorPrint( const Color &clr, const char *pMessage );
	virtual void Print( const char *pMessage );
	virtual void DPrint( const char *pMessage );

	// ISteamMatchmakingServerListResponse
	virtual void ServerResponded( HServerListRequest hRequest, int iServer );
	virtual void ServerFailedToRespond( HServerListRequest hRequest, int iServer );
	virtual void RefreshComplete( HServerListRequest hRequest, EMatchMakingServerResponse response );

	ICvar *GetCvar();
	IVEngineClient *GetEngine();
	IEngineSound *GetEngineSound();
	bool HandlesEscape() const;
	IInputSystem *GetInputSystem();
	IFileSystem *GetFileSystem();
	ILocalize *GetLocalize();
	IEngineVGui *GetEngineVGui();
	vgui::IVGui *GetVGui();
	vgui::ISurface *GetSurface();
	vgui::IPanel *GetPanel();
	vgui::IInput *GetInput();
	ISteamFriends *GetSteamFriends();
	ISteamMatchmakingServers *GetSteamMatchmakingServers();
	ISteamUtils *GetSteamUtils();
	IAchievementMgr *GetAchievementMgr();

	bool ShouldUpdateProgressBar();
	void SetShouldUpdateProgressBar( bool bUpdate );
	bool GetRootPanelVisibility();
	void SetRootPanelVisibility( bool bVisible );

	bool SendMessage( const char *pMessage );
	void ReleaseHeldKeys();
	void ShowConsole();
	void HideConsole();
	void ClearConsole();
	void RequestTeamSelection();
	void LeaveServer( const char *pszCommands );

	bool IsSoundStillPlaying( int nSoundId );
	void StopSoundById( int nSoundId );
	void SetVolumeById( int nSoundId, float flVolume );
	void StopAllAmbientSounds();
	int PlayAmbientSound( const char *pSoundName, float flVolume );

private:
	void OnServerResponse( HServerListRequest hRequest, int iServer, bool bResponded );

	ProxyGameUIData *m_pData;
};

ProxyGameUI *BMSGameUI();

// A JSON object sent to the external UI ({ "id": ..., members... }). Members of arrays pass a NULL name.
class ProxyUIMessage
{
public:
	ProxyUIMessage( const char *pszId );
	~ProxyUIMessage();

	void AddBool( const char *pszName, bool bValue );
	void AddInt( const char *pszName, int nValue );
	void AddFloat( const char *pszName, float flValue );
	void AddString( const char *pszName, const char *pszValue );
	void BeginArray( const char *pszName );
	void EndArray();
	void BeginObject( const char *pszName );
	void EndObject();

	// Closes every open array and object.
	const char *GetString();

private:
	struct Impl;
	Impl *m_pImpl;
};

// Parses a JSON object from the external UI into KeyValues named "message"; NULL if it isn't one.
KeyValues *ProxyUI_ParseMessage( const char *pszMessage );

// ProxyUIEngineClient's file (link 275).
IProxyUIEngineClient *GetProxyUIEngineClient();
bool ProxyUI_IsOldGameUI();
void ProxyUI_RequestTeamSelection();
void ProxyUI_SendMessage( ProxyUIMessage &message );
void ProxyUI_SendTeamState();
void ProxyUI_OnConnectToServer( uint32 unIP, int nConnectionPort, int nQueryPort );
void ProxyUI_OnDisconnectFromServer();
void ProxyUI_UpdateServerHistory();
void ProxyUI_UpdateControllerBindings();

// scripts/playermodel_manifest.txt (init_0276)
KeyValues *ProxyUI_GetCharacterManifest();
KeyValues *ProxyUI_FindCharacter( const char *pName );
int ProxyUI_GetCharacterSkinCount( KeyValues *pCharacter );

class ProxyUICharacterPreview;

class ProxyUIRootPanel : public vgui::Panel
{
	DECLARE_CLASS_SIMPLE( ProxyUIRootPanel, vgui::Panel );

public:
	ProxyUIRootPanel();
	~ProxyUIRootPanel();

	virtual void OnCursorMoved( int x, int y );
	virtual void OnMousePressed( vgui::MouseCode code );
	virtual void OnMouseDoublePressed( vgui::MouseCode code );
	virtual void OnMouseReleased( vgui::MouseCode code );
	virtual void OnMouseWheeled( int delta );
	virtual void OnKeyCodePressed( vgui::KeyCode code );
	virtual void OnKeyCodeReleased( vgui::KeyCode code );
	virtual void OnKeyTyped( wchar_t unichar );
	virtual void SetKeyBoardInputEnabled( bool state );
	virtual void SetMouseInputEnabled( bool state );
	virtual void Paint();

	void Update( float flFrameTime );
	void SetExternalUI( IProxyExternalUI *pExternalUI );
	void SetBackgroundBlur( bool bEnabled );
	void RequestKeyCapture();
	void CancelKeyCapture();
	unsigned int CompareExchangeShareableTextureLock( unsigned int nExchange, unsigned int nComparand );
	unsigned int LoadShareableTextureLock();
	void ShowCharacterPreview( const char *pModel, int nSkin, float flYaw, int x, int y, int w, int h );
	void SetCharacterPreviewOpacity( float flOpacity );
	void HideCharacterPreview();
	void Reload();

private:
	void UpdateTexture();
	void PaintBackgroundBlur();

	int							m_nTextureID;
	uintp						m_hShareableTexture;
	int							m_nTextureWide;
	int							m_nTextureTall;
	bool						m_bKeyCapture;
	IProxyExternalUI			*m_pExternalUI;
	ProxyUICharacterPreview		*m_pCharacterPreview;
	bool						m_bBackgroundBlur;
	float						m_flBackgroundBlur;
};

ProxyUIRootPanel *GetProxyUIRootPanel();

#endif // BMS_PROXYUI_H
