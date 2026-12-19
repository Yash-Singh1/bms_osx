//========= Copyright Valve Corporation, All rights reserved. ============//

#include "cbase.h"
#include "ai_behavior_heal.h"
#include "ai_behavior_fear.h"
#include "ai_basecolleague.h"
#include "props.h"
#include "npc_talker.h"
#include "hl2_player.h"

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

ConVar sk_human_scientist_health( "sk_human_scientist_health", "0", 0 );
ConVar sk_human_scientist_heal_amount( "sk_human_scientist_heal_amount", "0", 0 );
ConVar sk_human_scientist_heal_recharge_time( "sk_human_scientist_heal_recharge_time", "0", 0 );
ConVar sk_human_scientist_min_target_health( "sk_human_scientist_min_target_health", "0", 0 );
ConVar sk_human_scientist_heal_distance( "sk_human_scientist_heal_distance", "0", 0 );

class CScientist_BehaviorHeal : public CAI_BehaviorHeal
{
public:
	DECLARE_CLASS( CScientist_BehaviorHeal, CAI_BehaviorHeal );

	CScientist_BehaviorHeal()
	{
		m_pHealTarget = NULL;
	}

	virtual bool CanSelectSchedule()
	{
		if ( !m_pHealTarget )
			return false;

		return BaseClass::CanSelectSchedule();
	}

	virtual CBaseEntity *FindHealTarget();

	virtual void OnHealTarget( CBaseEntity *pTarget )
	{
		BaseClass::OnHealTarget( pTarget );
		m_pHealTarget = NULL;
	}

	CBaseEntity *m_pHealTarget;
};

static int AE_TOGGLE_SYRINGE;

class CNPC_Human_Scientist : public CAI_BaseColleague
{
public:
	DECLARE_CLASS( CNPC_Human_Scientist, CAI_BaseColleague );
	DECLARE_DATADESC();

	virtual void Spawn()
	{
		BaseClass::Spawn();

		SetHealth( sk_human_scientist_health.GetFloat() );
		SetMaxHealth( sk_human_scientist_health.GetFloat() );

		CapabilitiesRemove( bits_CAP_USE_WEAPONS );
		CapabilitiesRemove( bits_CAP_FRIENDLY_DMG_IMMUNE );

		NPCInit();

		m_HealBehavior.SetHealAmount( sk_human_scientist_health.GetInt() );
		m_HealBehavior.SetHealthThreshold( sk_human_scientist_min_target_health.GetFloat() );
		m_HealBehavior.SetHealRearmTime( sk_human_scientist_heal_recharge_time.GetFloat() );
		m_HealBehavior.SetMaxHealDistance( sk_human_scientist_heal_distance.GetFloat() );
	}

	virtual void Precache()
	{
		PrecacheScriptSound( "NPC_Scientist.Death" );

		BaseClass::Precache();

		SelectModel();
		PropBreakablePrecacheAll( GetModelName() );
	}

	virtual Class_T Classify();

	virtual void Event_Killed( const CTakeDamageInfo &info )
	{
		// Eli and Kleiner skip the healing behavior in CreateBehaviors.
		if ( m_HealBehavior.GetOuter() )
			m_HealBehavior.OnKilled();
		BaseClass::Event_Killed( info );
	}

	virtual void Use( CBaseEntity *pActivator, CBaseEntity *pCaller, USE_TYPE useType, float value )
	{
		if ( m_HealBehavior.GetOuter() && m_HealBehavior.ShouldHealTarget( pActivator ) )
		{
			m_HealBehavior.m_pHealTarget = pActivator;
			if ( m_HealBehavior.CanSelectSchedule() )
			{
				m_HealBehavior.m_pHealTarget = pActivator;
				return;
			}

			m_HealBehavior.m_pHealTarget = NULL;
		}

		BaseClass::Use( pActivator, pCaller, useType, value );
	}

	virtual bool Weapon_CanUse( CBaseCombatWeapon *pWeapon );

	virtual void DeathSound( const CTakeDamageInfo &info )
	{
		if ( IsEFlagSet( EFL_IS_BEING_LIFTED_BY_BARNACLE ) )
			return;

		EmitSound( "NPC_Scientist.Death" );
	}

	virtual void SpeakSentence( int sentenceType )
	{
#ifdef _MSC_VER
		switch ( sentenceType )
		{
		case 2:
			Speak( "TLK_HEAL" );
			break;

		default:
			BaseClass::SpeakSentence( sentenceType );
			break;
		}
#else
		if ( sentenceType == 2 )
		{
			Speak( "TLK_HEAL" );
			return;
		}

		BaseClass::SpeakSentence( sentenceType );
#endif
	}

	virtual bool ShouldLookForBetterWeapon();

	virtual bool CreateBehaviors()
	{
		AddBehavior( &m_FearBehavior );
		AddBehavior( &m_HealBehavior );

		return BaseClass::CreateBehaviors();
	}

	virtual bool ShouldBehaviorSelectSchedule( CAI_BehaviorBase *pBehavior )
	{
		if ( pBehavior == &m_HealBehavior )
		{
			if ( GetEnemy() || m_FearBehavior.CanSelectSchedule() || HasCondition( COND_HEAR_DANGER ) )
				return false;

			if ( IsPredisaster() || IsProvoked() )
				return false;
		}

		return true;
	}
	virtual void SelectModel()
	{
		if ( GetModelName() == NULL_STRING )
		{
			SetModelName( AllocPooledString( "models/humans/scientist.mdl" ) );
		}
	}

	virtual bool IgnorePlayerPushing()
	{
		return BaseClass::IgnorePlayerPushing() || ( m_HealBehavior.GetOuter() && m_HealBehavior.IsHealing() );
	}

	DEFINE_CUSTOM_AI;

protected:
	CAI_FearBehavior		m_FearBehavior;		// 0x1544
	CScientist_BehaviorHeal	m_HealBehavior;		// 0x157c
	// sizeof 5544 (0x15a8)
};

class CNPC_Eli : public CNPC_Human_Scientist
{
public:
	DECLARE_CLASS( CNPC_Eli, CNPC_Human_Scientist );

	virtual bool CreateBehaviors()
	{
		return CAI_BaseColleague::CreateBehaviors();
	}

	virtual void SelectModel()
	{
		SetModelName( AllocPooledString( "models/humans/scientist_eli.mdl" ) );
	}
};

class CNPC_Human_Scientist_Female : public CNPC_Human_Scientist
{
public:
	DECLARE_CLASS( CNPC_Human_Scientist_Female, CNPC_Human_Scientist );

	virtual void Precache()
	{
		PrecacheScriptSound( "NPC_Scientist_Female.Death" );

		BaseClass::Precache();
	}

	virtual void DeathSound( const CTakeDamageInfo &info )
	{
		if ( IsEFlagSet( EFL_IS_BEING_LIFTED_BY_BARNACLE ) )
			return;

		EmitSound( "NPC_Scientist_Female.Death" );
	}

	virtual void SelectModel()
	{
		SetModelName( AllocPooledString( "models/humans/scientist_female.mdl" ) );
	}
};

class CNPC_Kleiner : public CNPC_Human_Scientist
{
public:
	DECLARE_CLASS( CNPC_Kleiner, CNPC_Human_Scientist );

	virtual bool CreateBehaviors()
	{
		return CAI_BaseColleague::CreateBehaviors();
	}

	virtual void SelectModel()
	{
		SetModelName( AllocPooledString( "models/humans/scientist_kliener.mdl" ) );
	}
};

AI_BEGIN_CUSTOM_NPC( npc_cnpc_human_scientist, CNPC_Human_Scientist )

	DECLARE_ANIMEVENT( AE_TOGGLE_SYRINGE )

AI_END_CUSTOM_NPC()

// Generated from server_srv.so's datatables.
// Items are in retail construction order.

BEGIN_DATADESC( CNPC_Human_Scientist )	// base CAI_BaseColleague
END_DATADESC()

LINK_ENTITY_TO_CLASS( npc_human_scientist, CNPC_Human_Scientist );	// sizeof 5544

LINK_ENTITY_TO_CLASS( npc_human_scientist_female, CNPC_Human_Scientist_Female );	// sizeof 5544

LINK_ENTITY_TO_CLASS( npc_human_scientist_eli, CNPC_Eli );	// sizeof 5544

LINK_ENTITY_TO_CLASS( npc_eli, CNPC_Eli );	// sizeof 5544

LINK_ENTITY_TO_CLASS( npc_human_scientist_kleiner, CNPC_Kleiner );	// sizeof 5544

LINK_ENTITY_TO_CLASS( npc_kleiner, CNPC_Kleiner );	// sizeof 5544

CBaseEntity *CScientist_BehaviorHeal::FindHealTarget()
{
	return m_pHealTarget;
}

Class_T CNPC_Human_Scientist::Classify()
{
	return IsGameEndAlly() ? CLASS_PLAYER_ALLY_VITAL : CLASS_HUMAN_PASSIVE;
}

bool CNPC_Human_Scientist::Weapon_CanUse( CBaseCombatWeapon *pWeapon )
{
	return false;
}

bool CNPC_Human_Scientist::ShouldLookForBetterWeapon()
{
	return false;
}
