//========= Copyright Crowbar Collective, All rights reserved. ============//
//
// Purpose: Healing crystals around the Nihilanth's chamber.
//
//=============================================================================//

#include "cbase.h"
#include "npc_nihilanth_pylon.h"
#include "npc_nihilanth.h"
#include "particle_parse.h"
#include "hl2_shareddefs.h"

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

#define PYLON_MODEL			"models/props_xen/nil_pylon.mdl"
#define PYLON_HEALTH		50

LINK_ENTITY_TO_CLASS( nihilanth_pylon, CNPC_NihilanthPylon );

BEGIN_DATADESC( CNPC_NihilanthPylon )
	DEFINE_FIELD( m_isDead, FIELD_BOOLEAN ),
	DEFINE_FIELD( m_isOpen, FIELD_BOOLEAN ),
	DEFINE_FIELD( m_bGodModeOn, FIELD_BOOLEAN ),
	DEFINE_FIELD( m_hp, FIELD_FLOAT ),
	DEFINE_FIELD( m_JustKilledFlag, FIELD_BOOLEAN ),
	DEFINE_FIELD( m_pMyNihi, FIELD_CLASSPTR ),
	DEFINE_KEYFIELD( m_bHealNihi, FIELD_BOOLEAN, "bHealNihi" ),
	DEFINE_KEYFIELD( m_bHealShield, FIELD_BOOLEAN, "bHealShield" ),
	DEFINE_OUTPUT( m_CrystalKilled, "CrystalKilled" ),
	DEFINE_OUTPUT( m_OnDangerWarningReceived, "OnDangerWarningReceived" ),
	DEFINE_OUTPUT( m_Crystal_Open, "OnCrystal_Open" ),
	DEFINE_OUTPUT( m_Crystal_Closed, "OnCrystal_Closed" ),
	DEFINE_INPUTFUNC( FIELD_VOID, "DangerWarning", InputDangerWarning ),
	DEFINE_THINKFUNC( AnimThink ),
END_DATADESC()

//-----------------------------------------------------------------------------
CNPC_NihilanthPylon::CNPC_NihilanthPylon()
{
	m_pMyNihi = NULL;
	m_bHealNihi = true;
	m_bHealShield = true;
	m_bGodModeOn = true;
}

//-----------------------------------------------------------------------------
void CNPC_NihilanthPylon::Precache( void )
{
	BaseClass::Precache();

	PrecacheModel( PYLON_MODEL );
	PrecacheScriptSound( "sfx.xen.object.crystaldamage" );
	PrecacheParticleSystem( "pylon_heal_damage" );
}

//-----------------------------------------------------------------------------
void CNPC_NihilanthPylon::Spawn( void )
{
	const char *szModel = STRING( GetModelName() );
	if ( !szModel || !*szModel )
	{
		szModel = PYLON_MODEL;
	}

	SetCollisionGroup( BMSCOLLISION_GROUP_NIHILANTH );
	PrecacheModel( szModel );
	SetModel( szModel );
	Precache();

	BaseClass::Spawn();

	SetMoveType( MOVETYPE_NONE );
	CollisionProp()->SetSolid( SOLID_BBOX );
	CollisionProp()->SetSolidFlags( FSOLID_NOT_STANDABLE );
	m_takedamage = DAMAGE_YES;

	m_hp = PYLON_HEALTH;
	m_isDead = false;
	m_isOpen = false;
	m_JustKilledFlag = false;

	SetMaxHealth( PYLON_HEALTH );
	SetHealth( m_hp );

	SetThink( &CNPC_NihilanthPylon::AnimThink );
	SetNextThink( gpGlobals->curtime + 0.05f );

	CollisionProp()->SetSolid( SOLID_NONE );
	CollisionProp()->SetSolidFlags( FSOLID_NOT_SOLID );
}

//-----------------------------------------------------------------------------
void CNPC_NihilanthPylon::AnimThink( void )
{
	StudioFrameAdvance();
	SetNextThink( gpGlobals->curtime + 0.05f );
}

//-----------------------------------------------------------------------------
void CNPC_NihilanthPylon::PopulatePoseParameters( void )
{
	BaseClass::PopulatePoseParameters();
}

//-----------------------------------------------------------------------------
void CNPC_NihilanthPylon::OnRestore( void )
{
	BaseClass::OnRestore();

	if ( !m_isDead )
	{
		m_pMyNihi->RegisterPylon( this );
	}
}

//-----------------------------------------------------------------------------
Class_T CNPC_NihilanthPylon::Classify( void )
{
	return CLASS_NIHILANTH;
}

//-----------------------------------------------------------------------------
void CNPC_NihilanthPylon::InputDangerWarning( inputdata_t &inputdata )
{
	if ( !m_isDead )
	{
		m_OnDangerWarningReceived.FireOutput( this, this );
	}
}

//-----------------------------------------------------------------------------
void CNPC_NihilanthPylon::TraceAttack( const CTakeDamageInfo &inputInfo, const Vector &vecDir, trace_t *ptr, CDmgAccumulator *pAccumulator )
{
	CTakeDamageInfo info = inputInfo;

	bool bSpecial = ( ptr->hitgroup & 0x1000 ) != 0;
	if ( bSpecial )
	{
		info = CTakeDamageInfo( this, this, 0, DMG_GENERIC );
	}

	if ( !m_bGodModeOn )
	{
		QAngle angles;
		VectorAngles( vecDir, angles );
		DispatchParticleEffect( "pylon_heal_damage", info.GetDamagePosition(), angles );
		EmitSound( "sfx.xen.object.crystaldamage" );
	}

	BaseClass::TraceAttack( info, vecDir, ptr, pAccumulator );
}

//-----------------------------------------------------------------------------
int CNPC_NihilanthPylon::OnTakeDamage( const CTakeDamageInfo &info )
{
	if ( m_bGodModeOn )
		return 0;

	if ( m_isDead )
		return 0;

	CBaseEntity *pAttacker = info.GetAttacker();
	if ( pAttacker && ( pAttacker == m_pMyNihi || pAttacker->GetOwnerEntity() == m_pMyNihi ) )
	{
		DevMsg( "xxxx NIHI Cant destroy his own crystals \n" );
		return 0;
	}

	if ( m_isOpen )
	{
		m_hp -= info.GetDamage();
		if ( m_hp < 0 )
		{
			KillTheCrystal();
		}
	}

	return 0;
}

//-----------------------------------------------------------------------------
void CNPC_NihilanthPylon::Event_Killed( const CTakeDamageInfo &info )
{
}

//-----------------------------------------------------------------------------
void CNPC_NihilanthPylon::KillTheCrystal( void )
{
	m_isDead = true;
	ResetSequence( LookupSequence( "explode" ) );
	m_JustKilledFlag = true;
	m_CrystalKilled.FireOutput( this, this );
	m_pMyNihi->UnRegisterPylon( this );
}

//-----------------------------------------------------------------------------
void CNPC_NihilanthPylon::OpenCrystal( void )
{
	CollisionProp()->SetSolid( SOLID_BBOX );
	CollisionProp()->RemoveSolidFlags( FSOLID_NOT_SOLID );
	ResetSequence( LookupSequence( "deploy" ) );
	m_isOpen = true;
	m_bGodModeOn = false;
	m_Crystal_Open.FireOutput( this, this );
}

//-----------------------------------------------------------------------------
void CNPC_NihilanthPylon::CloseCrystal( void )
{
	if ( m_isDead )
		return;

	CollisionProp()->SetSolid( SOLID_NONE );
	CollisionProp()->SetSolidFlags( FSOLID_NOT_SOLID );
	ResetSequence( LookupSequence( "retract" ) );
	m_isOpen = false;
	m_bGodModeOn = true;
	DevMsg( "NihilanthPylon_Closed output fired - %s \n", STRING( GetEntityName() ) );
	m_Crystal_Closed.FireOutput( this, this );
}

//-----------------------------------------------------------------------------
bool CNPC_NihilanthPylon::DidPylonJustGotKilled( void )
{
	if ( m_JustKilledFlag )
	{
		m_JustKilledFlag = false;
		return true;
	}

	return false;
}

//-----------------------------------------------------------------------------
void CNPC_NihilanthPylon::RegisterNihi( CNPC_Nihilanth *pNihi )
{
	m_pMyNihi = pNihi;
}
