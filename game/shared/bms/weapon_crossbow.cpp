//========= Copyright Valve Corporation, All rights reserved. ============//
//
// Purpose: Crossbow
//
//=============================================================================//

#include "cbase.h"
#include "bms_weapon_base_ironsights.h"
#include "bms_shareddefs.h"
#include "bms_viewmodel.h"
#include "in_buttons.h"
#include "gamerules.h"

#ifdef CLIENT_DLL
#include "c_bms_player.h"
#include "bone_setup.h"
#else
#include "bms_player.h"
#include "bms_basedetenator.h"
#include "env_xbow_bolt_trail.h"
#include "te_effect_dispatch.h"
#endif

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

#ifdef CLIENT_DLL
#define CWeapon_Crossbow C_Weapon_Crossbow
#endif

#ifndef CLIENT_DLL
// bms_tracerbullet.cpp
class CTracerBullet : public CBaseEntity
{
public:
	bool Start( const Vector &vecStart, const Vector &vecEnd, CBaseEntity *pOwner, float flSpeed, float flDamage );
};
#endif

#ifndef CLIENT_DLL
ConVar sk_crossbow_tracer_speed( "sk_crossbow_tracer_speed", "8000", 0 );
ConVar sk_crossbow_tracer_enabled( "sk_crossbow_tracer_enabled", "1", 0, "Use the faster tracer bullet type in Single-player." );
#else
ConVar sk_weapon_crossbow_bolt_advance_speed( "sk_weapon_crossbow_bolt_advance_speed", "2", FCVAR_CHEAT );
#endif

class CWeapon_Crossbow : public CBlackMesaBaseWeaponIronSights
{
public:
	DECLARE_CLASS( CWeapon_Crossbow, CBlackMesaBaseWeaponIronSights );
	DECLARE_NETWORKCLASS();
	DECLARE_PREDICTABLE();
	DECLARE_ACTTABLE();

	CWeapon_Crossbow();

#ifndef CLIENT_DLL
	virtual void	UpdateOnRemove( void );
	virtual void	OnRestore( void );
#else
	virtual void	OnDataChanged( DataUpdateType_t updateType );
	virtual void	ClientThink( void );
	virtual bool	OnFireEvent( C_BaseViewModel *pViewModel, const Vector &origin, const QAngle &angles, int event, const char *options );
	virtual bool	ShouldDrawCrosshair( void );
#endif
	virtual void	Precache( void );
	virtual int		GetWeaponID( void ) const;
#ifndef CLIENT_DLL
	virtual bool	Deploy( void );
	virtual bool	Holster( CBaseCombatWeapon *pSwitchingTo = NULL );
	virtual void	ItemPostFrame( void );
#endif
	virtual void	WeaponIdle( void );
	virtual bool	Reload( void );
	virtual Activity GetReloadActivity( void );
	virtual void	PrimaryAttack( void );
	virtual Activity GetPrimaryAttackActivity( void );
	virtual Activity GetSecondaryAttackActivity( void );
	virtual Activity GetDrawActivity( void ) const;
	virtual Activity GetHolsterActivity( void ) const;
	virtual WeaponAttackMode_t GetCurrentAttackMode( void ) const;
	virtual void	OnSprintEntered( void );
	virtual void	OnSprintLeaved( void );
	virtual bool	ShouldPlaySprintAnim( void ) const;
	virtual Activity GetIdleActivity( void ) const;
	virtual Activity GetISToggleActivity( void ) const;
#ifndef CLIENT_DLL
	virtual bool	IronSightsEnabled( void ) const;
#endif
	virtual bool	SkipAnimations( void ) const;
#ifdef CLIENT_DLL
	// Retail overrides these in the client only; the server keeps CBlackMesaBaseWeapon's.
	virtual bool	Has3DScope( void ) const;
	virtual bool	Using3DScope( void ) const;
#endif

	virtual bool	FireBolt( bool bHitscan );
	virtual bool	FireHitscanBolt( void );
	virtual bool	IsOwnerInIronsightsClassic( void ) const;
	virtual Activity GetCrossbowRearmActivity( void ) const;
#ifdef CLIENT_DLL
	virtual void	UpdateBoltAdvance( void );
#endif

	void			CheckRearmActivityState( void );	inline void CheckRearmActivityStateInline( void );
	void			DartLiveUpdate( void );
#ifdef CLIENT_DLL
	void			UpdateBoltAdvancePoseParam( void );
	void			UpdateBoltAdvanceTarget( void );
#endif

private:
#ifdef CLIENT_DLL
	float			m_flBoltAdvanceTarget;
	bool			m_bBoltAdvancing;
	float			m_flLastAttackTime;
	float			m_flBoltAdvanceCurrent;
	bool			m_bBoltAdvanceSnap;
#endif
	CNetworkVar( int, m_nBoltAdvancePoseParam );
	CNetworkVar( int, m_nDartLiveBodyGroup );
	CNetworkVar( bool, m_bNeedsToRearm );
};

int CWeapon_Crossbow::GetWeaponID( void ) const
{
	return WEAPON_CROSSBOW;
}

Activity CWeapon_Crossbow::GetReloadActivity( void )
{
	if ( m_iClip1 <= 0 )
		return ACT_VM_RELOAD_LONG;

	return ACT_VM_RELOAD;
}

WeaponAttackMode_t CWeapon_Crossbow::GetCurrentAttackMode( void ) const
{
	if ( InIronsights() && g_pGameRules->IsMultiplayer() )
		return WEAPON_ATTACK_SECONDARY;

	return WEAPON_ATTACK_PRIMARY;
}

acttable_t	CWeapon_Crossbow::m_acttable[] = 
{
	{ ACT_MP_STAND_IDLE,               ACT_BMMP_IDLE_CROSSBOW,              false },
	{ ACT_MP_RUN,                      ACT_BMMP_RUN_CROSSBOW,               false },
	{ ACT_MP_CROUCH_IDLE,              ACT_BMMP_IDLE_CROUCH_CROSSBOW,       false },
	{ ACT_MP_CROUCHWALK,               ACT_BMMP_WALK_CROUCH_CROSSBOW,       false },
	{ ACT_MP_GESTURE_RANGE_ATTACK,     ACT_BMMP_GESTURE_RANGE_ATTACK_CROSSBOW, false },
	{ ACT_MP_GESTURE_RELOAD,           ACT_BMMP_GESTURE_RELOAD_CROSSBOW,    false },
	{ ACT_MP_JUMP,                     ACT_BMMP_JUMP_CROSSBOW,              false },
	{ ACT_MP_JUMP_START,               ACT_BMMP_JUMP_START_CROSSBOW,        false },
	{ ACT_MP_JUMP_FLOAT,               ACT_BMMP_JUMP_FLOAT_CROSSBOW,        false },
	{ ACT_MP_JUMP_LAND,                ACT_BMMP_JUMP_LAND,                  false },
	{ ACT_MP_SWIM,                     ACT_BMMP_SWIM_CROSSBOW,              false },
};

IMPLEMENT_ACTTABLE( CWeapon_Crossbow );

BEGIN_PREDICTION_DATA( CWeapon_Crossbow )
#ifdef CLIENT_DLL
	DEFINE_PRED_FIELD( m_flLastAttackTime, FIELD_FLOAT, FTYPEDESC_INSENDTABLE ),
#endif
END_PREDICTION_DATA()

IMPLEMENT_NETWORKCLASS_ALIASED( Weapon_Crossbow, DT_Weapon_Crossbow )

BEGIN_NETWORK_TABLE( CWeapon_Crossbow, DT_Weapon_Crossbow )
#ifdef CLIENT_DLL
	RecvPropInt( RECVINFO( m_nBoltAdvancePoseParam ) ),
	RecvPropInt( RECVINFO( m_nDartLiveBodyGroup ) ),
	RecvPropBool( RECVINFO( m_bNeedsToRearm ) ),
#else
	SendPropInt( SENDINFO( m_nBoltAdvancePoseParam ) ),
	SendPropInt( SENDINFO( m_nDartLiveBodyGroup ) ),
	SendPropBool( SENDINFO( m_bNeedsToRearm ) ),
#endif
END_NETWORK_TABLE()

LINK_ENTITY_TO_CLASS( weapon_crossbow, CWeapon_Crossbow );

#ifdef CLIENT_DLL
bool CWeapon_Crossbow::Has3DScope( void ) const
{
	return true;
}

bool CWeapon_Crossbow::Using3DScope( void ) const
{
	return InIronsights();
}
#endif

bool CWeapon_Crossbow::IsOwnerInIronsightsClassic( void ) const
{
	CBlackMesaPlayer *pPlayer = GetBlackMesaPlayer();
	if ( !pPlayer )
		return false;

#ifdef CLIENT_DLL
#ifdef _MSC_VER
	if ( pPlayer->m_bIronSightsClassicZoom || g_pGameRules->IsMultiplayer() )
		return true;
	return false;
#else
	return pPlayer->m_bIronSightsClassicZoom || g_pGameRules->IsMultiplayer();
#endif
#else
	return pPlayer->m_bIronSightsClassicZoom;
#endif
}

#ifdef CLIENT_DLL
bool CWeapon_Crossbow::ShouldDrawCrosshair( void )
{
	C_BlackMesaPlayer *pPlayer = ToBlackMesaPlayer( ToBasePlayer( GetOwner() ) );
	bool bClassic = pPlayer && ( pPlayer->m_bIronSightsClassicZoom || g_pGameRules->IsMultiplayer() );
	if ( bClassic && InIronsights() )
		return true;

	return !InIronsights();
}
#endif

Activity CWeapon_Crossbow::GetSecondaryAttackActivity( void )
{
	return BaseClass::GetSecondaryAttackActivity();
}

Activity CWeapon_Crossbow::GetHolsterActivity( void ) const
{
	if ( m_iClip1 == 0 )
		return ACT_CROSSBOW_HOLSTER_UNLOADED;

	return BaseClass::GetHolsterActivity();
}

void CWeapon_Crossbow::Precache( void )
{
#ifndef CLIENT_DLL
	UTIL_PrecacheOther( DetenatorIDToClassname( DETENATOR_BOLT ) );
#endif
	PrecacheScriptSound( "weapon_crossbow.SingleScoped" );

	BaseClass::Precache();
}

bool CWeapon_Crossbow::ShouldPlaySprintAnim( void ) const
{
	if ( m_bNeedsToRearm )
		return false;

	return BaseClass::ShouldPlaySprintAnim();
}

#ifndef CLIENT_DLL
bool CWeapon_Crossbow::IronSightsEnabled( void ) const
{
	if ( !g_pGameRules->IsMultiplayer() )
	{
		if ( GetActivity() == GetCrossbowRearmActivity() )
		{
			if ( !InIronsights() )
				return false;
		}
	}

	return BaseClass::IronSightsEnabled();
}

void CWeapon_Crossbow::OnRestore( void )
{
	BaseClass::OnRestore();

	m_bFiresUnderwater = true;
}

void CWeapon_Crossbow::UpdateOnRemove( void )
{
	BaseClass::UpdateOnRemove();
}

bool CWeapon_Crossbow::Holster( CBaseCombatWeapon *pSwitchingTo )
{
	return BaseClass::Holster( pSwitchingTo );
}
#endif

Activity CWeapon_Crossbow::GetPrimaryAttackActivity( void )
{
	if ( g_pGameRules->IsMultiplayer() )
	{
#ifdef CLIENT_DLL
		if ( InIronsights() && !( GetBlackMesaPlayer()->m_bIronSightsClassicZoom || g_pGameRules->IsMultiplayer() ) )
#else
		if ( InIronsights() && !GetBlackMesaPlayer()->m_bIronSightsClassicZoom )
#endif
			return m_iClip1 > 0 ? ACT_VM_PRIMARYATTACK_IS_MP : ACT_VM_PRIMARYATTACK_LASTROUND_IS_MP;

		return m_iClip1 > 0 ? ACT_VM_PRIMARYATTACK_MP : ACT_VM_PRIMARYATTACK_LASTROUND;
	}

	if ( InIronsights() )
		return m_iClip1 > 0 ? ACT_VM_PRIMARYATTACK_IS : ACT_VM_PRIMARYATTACK_LASTROUND_IS_MP;

	return m_iClip1 > 0 ? ACT_VM_PRIMARYATTACK : ACT_VM_PRIMARYATTACK_LASTROUND;
}

Activity CWeapon_Crossbow::GetCrossbowRearmActivity( void ) const
{
#ifdef _MSC_VER
	if ( !g_pGameRules->IsMultiplayer() && m_iClip1 > 0 )
	{
#ifdef CLIENT_DLL
		if ( InIronsights() && !( GetBlackMesaPlayer()->m_bIronSightsClassicZoom || g_pGameRules->IsMultiplayer() ) )
			return ACT_CROSSBOW_BOLT_BACK_UNLOADED;
#else
		if ( InIronsights() && !GetBlackMesaPlayer()->m_bIronSightsClassicZoom )
			return ACT_CROSSBOW_BOLT_BACK_UNLOADED;
#endif
		return ACT_CROSSBOW_BOLT_BACK;
	}

	return ACT_VM_IDLE;
#else
	if ( g_pGameRules->IsMultiplayer() )
		return ACT_VM_IDLE;

	if ( m_iClip1 <= 0 )
		return ACT_VM_IDLE;

#ifdef CLIENT_DLL
	if ( InIronsights() && !( GetBlackMesaPlayer()->m_bIronSightsClassicZoom || g_pGameRules->IsMultiplayer() ) )
		return ACT_CROSSBOW_BOLT_BACK_UNLOADED;
#else
	if ( InIronsights() && !GetBlackMesaPlayer()->m_bIronSightsClassicZoom )
		return ACT_CROSSBOW_BOLT_BACK_UNLOADED;
#endif

	return ACT_CROSSBOW_BOLT_BACK;
#endif
#line 304
}

Activity CWeapon_Crossbow::GetISToggleActivity( void ) const
{
	if ( m_iClip1 <= 0 )
		return ACT_CROSSBOW_IS_TO_IDLE_UNLOADED;

	if ( InIronsights() )
		return ACT_VM_IDLE_TO_IS;

	if ( m_bNeedsToRearm )
		return ACT_CROSSBOW_IS_TO_IDLE_UNLOADED;
	return ACT_VM_IS_TO_IDLE;
}

Activity CWeapon_Crossbow::GetDrawActivity( void ) const
{
	if ( m_iClip1 == 0 )
		return ACT_CROSSBOW_DRAW_UNLOADED;

	if ( m_bNeedsToRearm )
		return GetCrossbowRearmActivity();

	return BaseClass::GetDrawActivity();
}

Activity CWeapon_Crossbow::GetIdleActivity( void ) const
{
	if ( m_bNeedsToRearm )
		return GetCrossbowRearmActivity();

	if ( m_iClip1 <= 0 )
		return ACT_VM_IDLE_EMPTY;

	return BaseClass::GetIdleActivity();
}

void CWeapon_Crossbow::OnSprintEntered( void )
{
	if ( InIronsights() )
		return;

	CBlackMesaPlayer *pPlayer = GetBlackMesaPlayer();
	if ( GetActivity() == GetCrossbowRearmActivity() && m_bNeedsToRearm )
		return;

	if ( pPlayer )
	{
		SendWeaponAnim( ACT_VM_SPRINT_ENTER );
	}
}

void CWeapon_Crossbow::OnSprintLeaved( void )
{
	if ( InIronsights() )
		return;

	CBlackMesaPlayer *pPlayer = GetBlackMesaPlayer();
	if ( GetActivity() == GetCrossbowRearmActivity() && m_bNeedsToRearm )
		return;

	if ( pPlayer )
	{
		SendWeaponAnim( ACT_VM_SPRINT_LEAVE );
	}
}

bool CWeapon_Crossbow::Reload( void )
{
	bool bRet = BaseClass::Reload();
#ifndef CLIENT_DLL
	if ( bRet )
	{
		m_bNeedsToRearm = false;
	}
#endif

	return bRet;
}

#ifdef CLIENT_DLL
bool CWeapon_Crossbow::OnFireEvent( C_BaseViewModel *pViewModel, const Vector &origin, const QAngle &angles, int event, const char *options )
{
	if ( event == 50 )
	{
		m_bBoltAdvancing = true;
		return true;
	}

	return BaseClass::OnFireEvent( pViewModel, origin, angles, event, options );
}

void CWeapon_Crossbow::OnDataChanged( DataUpdateType_t updateType )
{
	BaseClass::OnDataChanged( updateType );

	if ( updateType == DATA_UPDATE_CREATED )
	{
		SetNextClientThink( CLIENT_THINK_ALWAYS );
	}
}

void CWeapon_Crossbow::ClientThink( void )
{
	if ( IsCarriedByLocalPlayer() && !IsActiveByLocalPlayer() )
		return;

	UpdateBoltAdvanceTarget();
	if ( m_iClip1 > 0 )
	{
		m_bBoltAdvancing = m_flBoltAdvanceCurrent != m_flBoltAdvanceTarget;
	}

	if ( ShouldMuzzleFlash() )
	{
		m_flLastAttackTime = gpGlobals->curtime;
		m_bBoltAdvancing = true;
		DisableMuzzleFlash();
	}

	UpdateBoltAdvance();

	BaseClass::ClientThink();
}
#endif

bool CWeapon_Crossbow::FireBolt( bool bHitscan )
{
	CBlackMesaPlayer *pPlayer = GetBlackMesaPlayer();
	if ( !pPlayer )
		return false;

	if ( m_iClip1 <= 0 )
		return false;

	bool bFired = false;

	Vector vecSrc = pPlayer->Weapon_ShootPosition();
	QAngle angAiming;
	pPlayer->GetAimAngles( angAiming );

	Vector vecForward;
	AngleVectors( angAiming, &vecForward );

#ifdef CLIENT_DLL
	bFired = true;
#else
	ConVarRef sk_detenator_bolt_airspeed( "sk_detenator_bolt_airspeed" );
	float flSpeed = sk_detenator_bolt_airspeed.IsValid() ? sk_detenator_bolt_airspeed.GetFloat() : 50.0f;

	CTraceFilterSkipTwoEntities filter( pPlayer, this, COLLISION_GROUP_NONE );
	trace_t tr;
	UTIL_TraceLine( vecSrc, vecSrc + vecForward * MAX_TRACE_LENGTH, MASK_SHOT & ~CONTENTS_WINDOW, &filter, &tr );

	if ( !g_pGameRules->IsMultiplayer() && sk_crossbow_tracer_enabled.GetBool() )
	{
		CTracerBullet *pTracer = (CTracerBullet *)CBaseEntity::Create( "tracerbullet", vecSrc, angAiming, NULL );
		ConVarRef sk_detenator_bolt_plr_dmg( "sk_detenator_bolt_plr_dmg" );
		pTracer->Start( vecSrc, tr.endpos, pPlayer, sk_crossbow_tracer_speed.GetFloat(), sk_detenator_bolt_plr_dmg.GetFloat() );
		bFired = pTracer != NULL;
	}
	else
	{
		CBlackMesaBaseDetonator *pBolt = CBlackMesaBaseDetonator::Create( DETENATOR_BOLT, tr.endpos, flSpeed, pPlayer, NULL );
		if ( pBolt && g_pGameRules->IsMultiplayer() )
		{
			pBolt->AcceptInput( "SetToExplode", this, this, variant_t(), 0 );
		}
		bFired = pBolt != NULL;
	}
#endif

	m_iClip1 -= 1;

	return bFired;
}

void CWeapon_Crossbow::PrimaryAttack( void )
{
	CBlackMesaPlayer *pPlayer = GetBlackMesaPlayer();
	if ( !pPlayer )
		return;

	WeaponAttackMode_t mode = GetCurrentAttackMode();

	bool bFired = false;
	if ( mode == WEAPON_ATTACK_PRIMARY )
	{
		bFired = FireBolt( g_pGameRules->IsMultiplayer() );
	}
	else if ( mode == WEAPON_ATTACK_SECONDARY )
	{
		if ( g_pGameRules->IsMultiplayer() )
			bFired = FireHitscanBolt();
		else
			bFired = FireBolt( false );
	}

	WeaponSound_t sound = m_iClip1 > 0 ? SINGLE : SPECIAL1;
	Activity activity = GetPrimaryAttackActivity();

#ifndef CLIENT_DLL
	if ( !g_pGameRules->IsMultiplayer() )
	{
		m_bNeedsToRearm = m_iClip1 > 0;
	}
#endif

	if ( bFired )
	{
		WeaponSound( sound, 0.0f );
		SendWeaponAnim( activity );

		float flNextAttack = MAX( GetFireRate( mode ), SequenceDuration() ) + gpGlobals->curtime;
		if ( mode == WEAPON_ATTACK_PRIMARY )
		{
			SetNextPrimaryAttack( flNextAttack, false );
		}
		else if ( mode == WEAPON_ATTACK_SECONDARY )
		{
			SetNextSecondaryAttack( flNextAttack, false );
		}

		SetWeaponIdleTime( gpGlobals->curtime );
		AddViewKick( mode, 1.0f );
		DoMuzzleFlash();
	}

	if ( g_pGameRules->IsMultiplayer() )
	{
		if ( InIronsights() && Clip1() > 0 )
		{
			ToggleIronSights();
		}
	}

#ifndef CLIENT_DLL
	pPlayer->OnMyWeaponFired( this );
#endif
}

#ifndef CLIENT_DLL
bool CWeapon_Crossbow::Deploy( void )
{
	bool bRet = BaseClass::Deploy();

	CBlackMesaViewModel *pViewModel = GetBlackMesaViewModel( 0 );
	if ( m_nBoltAdvancePoseParam == -1 )
	{
		if ( pViewModel )
		{
			m_nBoltAdvancePoseParam = LookupPoseParameter( "bolt_advance" );
		}
	}

	if ( m_nDartLiveBodyGroup == -1 )
	{
		if ( GetBlackMesaViewModel( 0 ) )
		{
			m_nDartLiveBodyGroup = FindBodygroupByName( "dart_live" );
		}
	}

#ifdef _MSC_VER
	pViewModel->m_nSkin = g_pGameRules->IsMultiplayer() ? 1 : 0;
#else
	bool bMP = g_pGameRules->IsMultiplayer();
	if ( pViewModel->m_nSkin != (int)bMP )
		pViewModel->m_nSkin = (int)bMP;
#endif

	return bRet;
#line 575
}
#endif

void CWeapon_Crossbow::WeaponIdle( void )
{
	if ( !HasWeaponIdleTimeElapsed() )
		return;

	CheckRearmActivityState();

	if ( IsLowered() )
	{
		SendWeaponAnim( ACT_VM_IDLE_LOWERED );
		return;
	}

	if ( ShouldFidget() )
	{
		SendWeaponAnim( ACT_VM_FIDGET );
		return;
	}

	Activity activity = GetIdleActivity();
	if ( GetActivity() == ACT_VM_PRIMARYATTACK_LASTROUND && InIronsights() )
	{
		ToggleIronSights();
		return;
	}

	if ( m_bNeedsToRearm )
	{
		SendWeaponAnimResetAttack( activity, 0.0f );
	}
	else
	{
		SendWeaponAnim( activity );
	}
}

#ifdef CLIENT_DLL
void CWeapon_Crossbow::UpdateBoltAdvance( void )
{
	if ( m_bBoltAdvancing && m_nBoltAdvancePoseParam >= 0 )
	{
		UpdateBoltAdvancePoseParam();
	}
}
#endif

#ifndef CLIENT_DLL
void CWeapon_Crossbow::ItemPostFrame( void )
{
	if ( !g_pGameRules->IsMultiplayer() )
	{
		CBlackMesaPlayer *pPlayer = GetBlackMesaPlayer();
		if ( pPlayer && m_flNextPrimaryAttack > gpGlobals->curtime )
		{
			pPlayer->m_nButtons &= ~IN_ATTACK;
		}
	}

	BaseClass::ItemPostFrame();

	if ( g_pGameRules->IsMultiplayer() )
		return;

	CBlackMesaPlayer *pPlayer = GetBlackMesaPlayer();
	if ( !pPlayer )
		return;

	if ( pPlayer->m_nButtons & IN_ATTACK2 )
	{
		CheckRearmActivityState();

		if ( m_bNeedsToRearm )
		{
			CBlackMesaViewModel *pViewModel = GetBlackMesaViewModel( 0 );
			if ( pViewModel )
			{
				Activity sequenceActivity = pViewModel->GetSequenceActivity( pViewModel->GetSequence() );
				Activity rearmActivity = GetCrossbowRearmActivity();
				if ( sequenceActivity != rearmActivity )
				{
					SendWeaponAnimResetAttack( rearmActivity, 0.0f );
				}
			}
		}
	}
}
#endif

CWeapon_Crossbow::CWeapon_Crossbow()
{
	m_nBoltAdvancePoseParam = -1;
	m_nDartLiveBodyGroup = -1;
	m_bFiresUnderwater = true;
	m_bAltFiresUnderwater = true;
	m_bNeedsToRearm = false;
#ifdef CLIENT_DLL
	m_flLastAttackTime = FLT_MAX;
	m_flBoltAdvanceCurrent = FLT_MAX;
	m_flBoltAdvanceTarget = 0.0f;
	m_bBoltAdvancing = false;
	m_bBoltAdvanceSnap = false;
#endif
}

inline void CWeapon_Crossbow::CheckRearmActivityStateInline( void )
{
	if ( !m_bNeedsToRearm )
		return;

	CBlackMesaViewModel *pViewModel = GetBlackMesaViewModel( 0 );
	if ( !pViewModel )
		return;

	if ( pViewModel->GetSequenceActivity( pViewModel->GetSequence() ) == GetCrossbowRearmActivity() && pViewModel->IsSequenceFinished() )
	{
		m_bNeedsToRearm = false;
	}
}

void CWeapon_Crossbow::CheckRearmActivityState( void )
{
	if ( !m_bNeedsToRearm )
		return;

	CBlackMesaViewModel *pViewModel = GetBlackMesaViewModel( 0 );
	if ( !pViewModel )
		return;

	if ( pViewModel->GetSequenceActivity( pViewModel->GetSequence() ) == GetCrossbowRearmActivity() )
	{
		if ( pViewModel->IsSequenceFinished() )
		{
			m_bNeedsToRearm = false;
		}
	}
}

void CWeapon_Crossbow::DartLiveUpdate( void )
{
}

#ifdef CLIENT_DLL
void CWeapon_Crossbow::UpdateBoltAdvancePoseParam( void )
{
	C_BlackMesaViewModel *pViewModel = GetBlackMesaViewModel( 0 );
	if ( !pViewModel )
		return;

	// A teleport can temporarily leave the viewmodel without its crossbow model.
	CStudioHdr *pStudio = pViewModel->GetModelPtr();
	if ( !pStudio || m_nBoltAdvancePoseParam < 0 || m_nBoltAdvancePoseParam >= pStudio->GetNumPoseParameters() )
		return;

	float flCurrent = Studio_GetPoseParameter( pStudio, m_nBoltAdvancePoseParam, pViewModel->GetPoseParameter( m_nBoltAdvancePoseParam ) );
	bool bSnap = m_bBoltAdvanceSnap;
	if ( !bSnap && fabs( flCurrent - m_flBoltAdvanceTarget ) > 1.0f )
	{
		m_bBoltAdvanceSnap = true;
		bSnap = true;
	}
	if ( bSnap )
	{
		pViewModel->SetPoseParameter( m_nBoltAdvancePoseParam, m_flBoltAdvanceTarget );
		m_bBoltAdvanceSnap = false;
		m_bBoltAdvancing = false;
	}
	else
	{
		float flValue = Approach( m_flBoltAdvanceTarget, flCurrent, sk_weapon_crossbow_bolt_advance_speed.GetFloat() * gpGlobals->frametime );
		m_flBoltAdvanceCurrent = pViewModel->SetPoseParameter( m_nBoltAdvancePoseParam, flValue );
		if ( m_flBoltAdvanceCurrent >= m_flBoltAdvanceTarget )
		{
			m_bBoltAdvancing = false;
		}
	}
}

void CWeapon_Crossbow::UpdateBoltAdvanceTarget( void )
{
	m_flBoltAdvanceTarget = GetWpnData().m_nClipSize - m_iClip1;
}
#endif

bool CWeapon_Crossbow::FireHitscanBolt( void )
{
	CBlackMesaPlayer *pPlayer = GetBlackMesaPlayer();
	if ( !pPlayer )
		return false;

	if ( m_iClip1 <= 0 )
		return false;

	Vector vecSrc = pPlayer->Weapon_ShootPosition();
	QAngle angAiming;
	pPlayer->GetAimAngles( angAiming );

	Vector vecForward;
	AngleVectors( angAiming, &vecForward );

#ifdef CLIENT_DLL
	EmitSound( "weapon_crossbow.SingleScoped" );
#else
	FireBullet( WEAPON_ATTACK_SECONDARY );

	trace_t tr;
	CTraceFilterSimple filter( GetOwner(), COLLISION_GROUP_NONE );
	UTIL_TraceLine( vecSrc, vecSrc + vecForward * 8192.0f, MASK_SHOT, &filter, &tr );

	if ( !( tr.surface.flags & SURF_SKY ) && tr.DidHit() )
	{
		UTIL_ImpactTrace( &tr, 0, DMG_BULLET );

		CRecipientFilter filter;
		filter.MakeReliable();
		filter.AddAllPlayers();
		filter.SetIgnorePredictionCull( true );

		if ( tr.DidHitWorld() )
		{
			CEffectData data;
			data.m_vOrigin = tr.endpos;
			data.m_vNormal = vecForward;
			te->DispatchEffect( filter, 0.0, tr.endpos, "BoltStaticImpact", data );
		}

		EmitSound( filter, entindex(), "weapon_crossbow.SingleScoped", &tr.endpos );

		Vector vecDir = -vecForward;
		te->Sparks( filter, 0.0, &tr.endpos, 1, 16, &vecDir );
	}

	CEnvCrossbowTracerEffect *pTracer = CREATE_ENTITY( CEnvCrossbowTracerEffect, "blackmesa_crossbow_tracer" );
	if ( pTracer )
	{
		DispatchSpawn( pTracer );
		pTracer->InitTracer( vecSrc, tr.endpos );
	}
#endif

	return true;
}

bool CWeapon_Crossbow::SkipAnimations( void ) const
{
	return g_pGameRules->IsMultiplayer();
}
