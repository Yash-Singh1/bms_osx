//========= Copyright Valve Corporation, All rights reserved. ============//
//
// Purpose: Black Mesa campaign metadata (VENGINE_GAMETYPES_VERSION001)
//
//===========================================================================//

#ifndef BMS_WIN32
#include "tier1/KeyValues.h"
#endif
#ifdef __wasi__
#include "tier1/UtlStringMap.h"
#else
#include "tier1/utlstringmap.h"
#endif
#include "tier1/fmtstr.h"
#include "tier1/convar.h"
#include "tier1/strtools.h"
#include "filesystem.h"
#include "filesystem_engine.h"
#include "engine/igametypes.h"
#include "mathlib/vector2d.h"

#ifndef BMS_WIN32
#include "tier0/memdbgon.h"
#endif

class CGameTypes : public IGameTypes
{
public:
	CGameTypes();
	virtual ~CGameTypes();

	virtual bool Initialize( bool force = false );
	virtual bool IsInitialized() const { return m_bInitialized; }
	virtual KeyValues *GetAllCampaigns();

	void DebugPrint();

private:
	void ParseCampaignFromFile( const char *pszFile, bool bBuiltIn, uint64 ullWorkshopId );

	bool m_bInitialized;
	KeyValues *m_pMetadata;
	CUtlStringMap< KeyValues * > m_mapCampaignFiles;
	CUtlStringMap< KeyValues * > m_mapCampaigns;
};

#ifdef BMS_WIN32
// Declare the game types before the KeyValues dump context so VC12 emits their vtables first.
#include "tier1/KeyValues.h"
#include "tier0/memdbgon.h"
#endif

static CGameTypes s_GameTypes;
EXPOSE_SINGLE_INTERFACE_GLOBALVAR( CGameTypes, IGameTypes, VENGINE_GAMETYPES_VERSION, s_GameTypes );

#ifndef BMS_WIN32
#include "gametype_commands.inl"
#endif

CGameTypes::CGameTypes() :
	m_bInitialized( false ),
	m_pMetadata( NULL )
{
}

CGameTypes::~CGameTypes()
{
	if ( m_pMetadata )
	{
		m_pMetadata->deleteThis();
		m_pMetadata = NULL;
	}
}

bool CGameTypes::Initialize( bool force )
{
	if ( !m_bInitialized || force )
	{
		if ( m_pMetadata )
		{
			m_pMetadata->deleteThis();
			m_pMetadata = NULL;
		}

		m_pMetadata = KeyValues::FromString( "BlackMesa", " GameModes {  singleplayer { } deathmatch { } } Campaigns {  } " );

		m_mapCampaignFiles.Purge();
		m_mapCampaigns.Purge();

		ParseCampaignFromFile( "campaigns/campaign_bm_sp.txt", true, 0 );
	}

	return true;
}

KeyValues *CGameTypes::GetAllCampaigns()
{
	return m_pMetadata ? m_pMetadata->FindKey( "Campaigns" ) : NULL;
}

#ifndef BMS_WIN32
#include "gametype_debug.inl"
#endif

void CGameTypes::ParseCampaignFromFile( const char *pszFile, bool bBuiltIn, uint64 ullWorkshopId )
{
	KeyValues *pGameModes = m_pMetadata->FindKey( "GameModes" );
	KeyValues *pCampaigns = m_pMetadata->FindKey( "Campaigns" );
	if ( !pCampaigns || !pGameModes )
		return;

	if ( m_mapCampaignFiles.Defined( pszFile ) )
		return;

	m_mapCampaignFiles[ pszFile ] = NULL;

	KeyValues *pCampaign = new KeyValues( "Campaign" );
	KeyValues::AutoDelete autodelete_pCampaign( pCampaign );

#if defined(__wasi__)
    extern bool BmsReadCampaign(IFileSystem*, KeyValues*);
    const bool current = bBuiltIn && !g_pFileSystem->FileExists(pszFile, "GAME");
    if(!(current ? BmsReadCampaign(g_pFileSystem, pCampaign) : pCampaign->LoadFromFile(g_pFileSystem, pszFile)))
#else
	if ( !pCampaign->LoadFromFile( g_pFileSystem, pszFile ) )
#endif
	{
		Warning( "CampaignManager:  Campaign file \"%s\" is malformed, failed to parse.\n", pszFile );
		return;
	}

	const char *szName = pCampaign->GetString( "name", NULL );
	const char *szVersion = pCampaign->GetString( "version", NULL );
	if ( !szName || !szVersion )
	{
		Warning( "CampaignManager:  Campaign file \"%s\" is missing name and version\n", pszFile );
		return;
	}

	for ( const char *pch = szName; *pch; ++pch )
	{
		if ( ( *pch < 'a' || *pch > 'z' ) && ( *pch < 'A' || *pch > 'Z' ) && ( (unsigned char)( *pch - '0' ) > 9 ) )
		{
			Warning( "CampaignManager:  Only alphanumeric characters allowed in campaign name: \"%s\" in \"%s\"\n", szName, pszFile );
			return;
		}
	}

	for ( const char *pch = szVersion; *pch; ++pch )
	{
		if ( (unsigned char)( *pch - '0' ) > 9 )
		{
			Warning( "CampaignManager:  Only numeric characters allowed in campaign version: \"%s\" in \"%s\"\n", szVersion, pszFile );
			return;
		}
	}

	KeyValues *pModes = pCampaign->FindKey( "modes" );
	if ( !pModes )
	{
		Warning( "CampaignManager:  Campaign file \"%s\" is missing data for any game modes\n", pszFile );
		return;
	}

	CFmtStr sCampaignTag( "%s_%s", szName, szVersion );

	if ( m_mapCampaigns.Defined( szName ) )
	{
		Warning( "CampaignManager:  Duplicate campaign \"%s\" in file \"%s\", already loaded from \"%s\".\n",
			szName, pszFile, m_mapCampaigns[ szName ]->GetString( "CfgFile", "" ) );
		return;
	}

	DevMsg( "\tCampaign %s ver %s loading...\n", szName, szVersion );

	const char *szDisplayTitle = pCampaign->GetString( "DisplayTitle", "" );
	if ( !szDisplayTitle || !*szDisplayTitle )
	{
		pCampaign->SetString( "DisplayTitle", szName );
	}

	pCampaign->SetName( szName );
	pCampaign->SetInt( "BuiltIn", bBuiltIn ? 1 : 0 );
	pCampaign->SetInt( "addon", bBuiltIn ? 0 : 1 );
	pCampaign->SetString( "CfgFile", pszFile );
	pCampaign->SetString( "CfgTag", sCampaignTag );
	pCampaign->SetUint64( "workshopid", ullWorkshopId );

	int numModes = 0;
	for ( KeyValues *pGameMode = pGameModes->GetFirstTrueSubKey(); pGameMode; pGameMode = pGameMode->GetNextTrueSubKey() )
	{
		KeyValues *pModeData = pModes->FindKey( pGameMode->GetName() );
		if ( !pModeData )
			continue;

		int numChapters = 0;
		while ( KeyValues *pChapter = pModeData->FindKey( CFmtStr( "%d", numChapters + 1 ) ) )
		{
			const char *szMap = pChapter->GetString( "map", "" );
			if ( !szMap || !*szMap )
			{
				const char *szMaps = pChapter->GetString( "maps", "" );
				bool bValidMap = false;
				if ( szMaps && *szMaps )
				{
					CUtlVector< char * > arrMaps;
					V_SplitString( szMaps, ",", arrMaps );
					if ( arrMaps.Count() > 0 )
					{
						pCampaign->SetString( "map", arrMaps[0] );
						bValidMap = true;
					}
					arrMaps.PurgeAndDeleteElements();
				}

				if ( !bValidMap )
				{
					Warning( "CampaignManager:  Campaign file \"%s\" has invalid map specified for modes/%s/%s\n",
						pszFile, pGameMode->GetName(), pChapter->GetName() );
					numChapters = 0;
					break;
				}
			}

			const char *szDisplayName = pChapter->GetString( "DisplayName", "" );
			if ( !szDisplayName || !*szDisplayName )
			{
				pChapter->SetString( "DisplayName", CFmtStr( "%s-%s", szName, pChapter->GetName() ) );
			}

			const char *szImage = pChapter->GetString( "image", "" );
			if ( !szImage || !*szImage )
			{
				pChapter->SetString( "image", "maps/unknown" );
			}

			pChapter->SetInt( "chapter", numChapters + 1 );
			++numChapters;
		}

		if ( !numChapters )
		{
			pModes->RemoveSubKey( pModeData );
			pModeData->deleteThis();
			Warning( "CampaignManager:  Campaign file \"%s\" has invalid settings for game mode %s\n", pszFile, pGameMode->GetName() );
			continue;
		}

		pModeData->SetInt( "chapters", numChapters );
		DevMsg( "\t\tloaded %d %s chapters.\n", numChapters, pGameMode->GetName() );
		++numModes;
	}

	if ( !numModes )
	{
		Warning( "CampaignManager:  Campaign file \"%s\" does not have valid data for any supported game mode\n", pszFile );
		return;
	}

	m_mapCampaignFiles[ pszFile ] = pCampaign;
	m_mapCampaigns[ szName ] = pCampaign;
	pCampaigns->AddSubKey( pCampaign );
	autodelete_pCampaign.Assign( NULL );

	CFmtStr sCampaignPath( "campaigns/%s", szName );
	for ( KeyValues *pGameMode = pGameModes->GetFirstTrueSubKey(); pGameMode; pGameMode = pGameMode->GetNextTrueSubKey() )
	{
		if ( pModes->FindKey( pGameMode->GetName() ) )
		{
			pGameMode->SetPtr( sCampaignPath, pCampaign );
		}
	}

	DevMsg( "\tCampaign %s ver %s loaded %d game modes.\n", szName, szVersion, numModes );
}

#ifdef BMS_WIN32
#include "gametype_commands.inl"
#endif
