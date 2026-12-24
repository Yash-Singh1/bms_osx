//========= Copyright Valve Corporation, All rights reserved. ============//
//
// Purpose: 
//
//=============================================================================//

#include "cbase.h"
#include "bms_gib_manager_shared.h"

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

bool CBlackMesaSharedGibManager::ShouldRemoveGib( CHandle< CBaseAnimating > hGib, int iGibType )
{
	return false;
}

bool CBlackMesaSharedGibManager::ShouldGib( const SBlackMesaGibCriteria &criteria )
{
	return false;
}

bool CBlackMesaSharedGibManager::ShouldSuppressGib( CBaseAnimating *pGib, int iGibType )
{
	return false;
}

void CBlackMesaSharedGibManager::RemoveGib( CBaseAnimating *pGib, int iGibType )
{
}

void CBlackMesaSharedGibManager::SetMaxGibCount( int iGibType, int nCount )
{
	m_nMaxGibCount[iGibType] = nCount;
}

void CBlackMesaSharedGibManager::SetIdealGibCount( int iGibType, int nCount )
{
	m_nIdealGibCount[iGibType] = nCount;
}

void CBlackMesaSharedGibManager::SetPerFrameGibRemovalCount( int iGibType, int nCount )
{
	m_nPerFrameGibRemovalCount[iGibType] = nCount;
}

CBlackMesaSharedGibManager::~CBlackMesaSharedGibManager()
{
}

void CBlackMesaSharedGibManager::PruneGibList( void )
{
	for ( int i = 0; i < BM_GIB_TYPE_COUNT; i++ )
	{
#ifdef BMS_WIN32_SERVER
		if ( (unsigned int)m_GibLists[i].Count() <= m_nIdealGibCount[i] )
			continue;

		unsigned int nRemoved = 0;
		for ( int it = m_GibLists[i].Head(); it != m_GibLists[i].InvalidIndex(); it = m_GibLists[i].Next( it ) )
		{
			CHandle< CBaseAnimating > hGib = m_GibLists[i][it];
			if ( !ShouldRemoveGib( hGib, i ) )
				continue;

			if ( hGib )
				RemoveGib( hGib, i );

			m_GibLists[i].Remove( it );

			if ( ++nRemoved >= m_nPerFrameGibRemovalCount[i] )
				break;
		}
#else
		CUtlLinkedList< CHandle< CBaseAnimating >, unsigned short > &list = m_GibLists[i];
		if ( m_nIdealGibCount[i] >= (unsigned int)list.Count() )
			continue;

		unsigned int nRemoved = 0;
		for ( int it = list.Head(), next; it != list.InvalidIndex(); it = next )
		{
			next = list.Next( it );
			CHandle< CBaseAnimating > hGib = list[it];
			if ( !ShouldRemoveGib( hGib, i ) )
				continue;

			if ( hGib )
				RemoveGib( hGib, i );

			list.Remove( it );

			if ( ++nRemoved >= m_nPerFrameGibRemovalCount[i] )
				break;
		}
#endif
	}
}

CBlackMesaSharedGibManager::CBlackMesaSharedGibManager( const char *pszName ) : CAutoGameSystemPerFrame( pszName )
{
	for ( int i = 0; i < BM_GIB_TYPE_COUNT; i++ )
	{
		m_nIdealGibCount[i] = 0;
		m_nMaxGibCount[i] = 0;
		m_nPerFrameGibRemovalCount[i] = 0;
	}
}

void CBlackMesaSharedGibManager::AddGib( CBaseAnimating *pGib, int iGibType )
{
	if ( pGib && iGibType < BM_GIB_TYPE_COUNT )
	{
		CHandle< CBaseAnimating > hGib = pGib;
		m_GibLists[iGibType].AddToTail( hGib );
	}
}
