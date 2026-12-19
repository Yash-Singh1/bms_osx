//========= Copyright Valve Corporation, All rights reserved. ============//
//
// Purpose: Base class of all Black Mesa weapons (attack modes from the weapon
//			params, lowering, fidgets, sprint animations, NPC firing).
//
//=============================================================================//

#include "cbase.h"
#include "bms_weapon_base.h"
#include "bms_shareddefs.h"
#include "in_buttons.h"
#include "gamerules.h"
#include "particle_parse.h"
#include "te_bullet.h"

#ifdef CLIENT_DLL
#include "c_bms_player.h"
#include "bms_viewmodel.h"
#include "c_te_legacytempents.h"
#include "tempent.h"
#include "te_brassejectmanager.h"
#include "newrenderer.h"
#include "bms_codelights.h"
#include "movevars_shared.h"
#include "vgui/ISurface.h"
#include "vgui_controls/Controls.h"
#else
#include "bms_player.h"
#include "bms_viewmodel.h"
#include "igameevents.h"
#include "ai_basenpc.h"
#include "soundent.h"
#include "npcevent.h"
#include "eventlist.h"
#endif

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

extern ConVar sv_always_run;
#ifndef CLIENT_DLL
extern int gEvilImpulse101;
extern void *SendProxy_SendActiveLocalWeaponDataTable( const SendProp *pProp, const void *pStruct, const void *pVarData, CSendProxyRecipients *pRecipients, int objectID );
#endif

#ifdef CLIENT_DLL
ConVar cl_weapon_shellbrass_enable( "cl_weapon_shellbrass_enable", "1", FCVAR_ARCHIVE );
ConVar cl_weapon_shellbrass_life( "cl_weapon_shellbrass_life", "1", FCVAR_ARCHIVE );
ConVar cl_bobcycle( "cl_bobcycle", "0.05", FCVAR_ARCHIVE, "How much is the cycle incremented" );
ConVar cl_bobup( "cl_bobup", "1.0", FCVAR_ARCHIVE, "Up/down movement for the weapon bob" );
ConVar cl_bobside( "cl_bobside", "0.5", FCVAR_ARCHIVE, "Left/right movement for the weapon bob" );

float g_verticalBob;
float g_lateralBob;
#endif

ConVar sv_tracereffects_limit_general( "sv_tracereffects_limit_general", "15", FCVAR_REPLICATED, "Limits the number of visible tracers per frame" );

static ConVar *s_pTracerLimitConVars[1] = { &sv_tracereffects_limit_general };
static float s_flEffectsFrameTime[1] = { 0.0f };
static int s_numEffectsThisFrame[1] = { 0 };

BEGIN_DATADESC( CBlackMesaBaseWeapon )
#ifndef CLIENT_DLL
	DEFINE_FIELD( m_flNextFidget, FIELD_FLOAT ),
	DEFINE_FIELD( m_bIsLowered, FIELD_BOOLEAN ),
	DEFINE_FIELD( m_bFirstDeploy, FIELD_BOOLEAN ),
#endif
END_DATADESC()

IMPLEMENT_NETWORKCLASS_ALIASED( BlackMesaBaseWeapon, DT_BlackMesaBaseWeapon )

BEGIN_NETWORK_TABLE_NOBASE( CBlackMesaBaseWeapon, DT_LocalActiveBlackMesaWeaponData )
#ifdef CLIENT_DLL
	RecvPropBool( RECVINFO( m_bReleasedAttack1Button ) ),
	RecvPropBool( RECVINFO( m_bReleasedAttack2Button ) ),
	RecvPropBool( RECVINFO( m_bHoldingAttack1Button ) ),
	RecvPropBool( RECVINFO( m_bHoldingAttack2Button ) ),
	RecvPropBool( RECVINFO( m_bIsLowered ) ),
#else
	SendPropBool( SENDINFO( m_bReleasedAttack1Button ) ),
	SendPropBool( SENDINFO( m_bReleasedAttack2Button ) ),
	SendPropBool( SENDINFO( m_bHoldingAttack1Button ) ),
	SendPropBool( SENDINFO( m_bHoldingAttack2Button ) ),
	SendPropBool( SENDINFO( m_bIsLowered ) ),
#endif
END_NETWORK_TABLE()

BEGIN_NETWORK_TABLE( CBlackMesaBaseWeapon, DT_BlackMesaBaseWeapon )
#ifdef CLIENT_DLL
	RecvPropDataTable( "LocalBlackMesaWeaponData", 0, 0, &REFERENCE_RECV_TABLE( DT_LocalActiveBlackMesaWeaponData ) ),
	RecvPropFloat( RECVINFO( m_flNextFidget ) ),
	RecvPropInt( RECVINFO( m_spawnflags ) ),
#else
	SendPropExclude( "DT_BaseAnimating", "m_nSequence" ),
	SendPropDataTable( "LocalBlackMesaWeaponData", 0, &REFERENCE_SEND_TABLE( DT_LocalActiveBlackMesaWeaponData ), SendProxy_SendActiveLocalWeaponDataTable ),
	SendPropFloat( SENDINFO( m_flNextFidget ) ),
	SendPropInt( SENDINFO( m_spawnflags ) ),
#endif
END_NETWORK_TABLE()

BEGIN_PREDICTION_DATA( CBlackMesaBaseWeapon )
#ifdef CLIENT_DLL
	DEFINE_PRED_FIELD( m_bReleasedAttack1Button, FIELD_BOOLEAN, FTYPEDESC_INSENDTABLE ),
	DEFINE_PRED_FIELD( m_bReleasedAttack2Button, FIELD_BOOLEAN, FTYPEDESC_INSENDTABLE ),
	DEFINE_PRED_FIELD( m_bHoldingAttack1Button, FIELD_BOOLEAN, FTYPEDESC_INSENDTABLE ),
	DEFINE_PRED_FIELD( m_bHoldingAttack2Button, FIELD_BOOLEAN, FTYPEDESC_INSENDTABLE ),
	DEFINE_PRED_FIELD( m_bIsLowered, FIELD_BOOLEAN, FTYPEDESC_INSENDTABLE ),
#endif
END_PREDICTION_DATA()

#ifndef CLIENT_DLL
ConVar sv_reload_point_enabled( "sv_reload_point_enabled", "1", FCVAR_CHEAT, "" );
#endif

bool CBlackMesaBaseWeapon::ForceWeaponSwitch( void ) const
{
	return CanPlayPickupAnimation();
}

bool CBlackMesaBaseWeapon::ShouldResetLower( void ) const
{
	return m_flNextPrimaryAttack > gpGlobals->curtime;
}

bool CBlackMesaBaseWeapon::CanLower( void )
{
	return ShouldResetLower() ? false : true;
}

void CBlackMesaBaseWeapon::PrimaryAttack( void )
{
	FireBullet( WEAPON_ATTACK_PRIMARY );
}

int CBlackMesaBaseWeapon::GetRandomBurst( void ) const
{
	return random->RandomInt( GetMinBurst(), GetMaxBurst() );
}

#ifndef CLIENT_DLL
float CBlackMesaBaseWeapon::CalcViewmodelBob( void )
{
	return 0.0f;
}

void CBlackMesaBaseWeapon::AddViewmodelBob( CBaseViewModel *viewmodel, Vector &origin, QAngle &angles )
{
}
#endif

void CBlackMesaBaseWeapon::WeaponIdle( void )
{
	if ( !HasWeaponIdleTimeElapsed() )
		return;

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

	SendWeaponAnim( GetIdleActivity() );
}

#ifndef CLIENT_DLL
void CBlackMesaBaseWeapon::SecondaryAttackNPC( void )
{
}
#endif

bool CBlackMesaBaseWeapon::IsPredicted( void ) const
{
	return g_pGameRules && g_pGameRules->IsMultiplayer();
}

Activity CBlackMesaBaseWeapon::GetDrawActivity( void ) const
{
	return CanPlayPickupAnimation() ? ACT_VM_PICKUP : ACT_VM_DRAW;
}

Activity CBlackMesaBaseWeapon::GetIdleActivity( void ) const
{
	return ShouldPlaySprintAnim() ? ACT_VM_SPRINT_IDLE : ACT_VM_IDLE;
}

int CBlackMesaBaseWeapon::GetShellCasingSound( void )
{
	return 32;
}

float CBlackMesaBaseWeapon::GetWeaponFov( void ) const
{
	return GetBlackMesaWpnData().m_flFovViewmodel;
}

int CBlackMesaBaseWeapon::GetMinBurst( void ) const
{
	return GetBlackMesaWpnData().m_NPCAttack.m_nBurstCountMin;
}

int CBlackMesaBaseWeapon::GetMaxBurst( void ) const
{
	return GetBlackMesaWpnData().m_NPCAttack.m_nBurstCountMax;
}

float CBlackMesaBaseWeapon::GetMinRestTime( void ) const
{
	return GetBlackMesaWpnData().m_NPCAttack.m_flRestTimeMin;
}

float CBlackMesaBaseWeapon::GetMaxRestTime( void ) const
{
	return GetBlackMesaWpnData().m_NPCAttack.m_flRestTimeMax;
}

#ifdef CLIENT_DLL
void C_BlackMesaBaseWeapon::AddViewmodelBob( C_BaseViewModel *viewmodel, Vector &origin, QAngle &angles )
{
	Vector	forward, right;
	AngleVectors( angles, &forward, &right, NULL );

	CalcViewmodelBob();

	VectorMA( origin, g_verticalBob, forward, origin );

	origin[2] += g_verticalBob * 0.1f;

	angles[ ROLL ]	+= g_verticalBob;
	angles[ PITCH ]	-= g_verticalBob;

	angles[ YAW ]	-= g_lateralBob;

	VectorMA( origin, g_lateralBob, right, origin );
}

void C_BlackMesaBaseWeapon::EjectBrass( const Vector &vecOrigin, const QAngle &angAngles, const char *pszEffect )
{
	const char *pszClassname = GetClassname();
	BrassEjectData_t *pData = BrassEjectManager()->GetEjectData( pszClassname, pszEffect );
	if ( !pData || !pData->fps_eject_model[0] )
		return;

	if ( !cl_weapon_shellbrass_enable.GetBool() )
		return;

	if ( enginetrace->GetPointContents( vecOrigin ) & MASK_SOLID )
		return;

	const model_t *pModel = engine->LoadModel( pData->fps_eject_model );
	if ( !pModel )
		return;

	for ( int i = 0; i < pData->casing_count; i++ )
	{
		Vector vecForward, vecRight, vecUp;
		AngleVectors( angAngles, &vecForward, &vecRight, &vecUp );

		QAngle angShell;
		VectorAngles( -vecUp, angShell );

		Vector vecAbsVel = GetAbsVelocity();
		Vector vecVelocity = ( vecForward * random->RandomFloat( pData->forward_speed_min, pData->forward_speed_max ) ) +
			( vecRight * random->RandomFloat( pData->right_speed_min, pData->right_speed_max ) ) +
			( vecUp * random->RandomFloat( pData->up_speed_min, pData->up_speed_max ) ) -
			vecAbsVel;

		C_LocalTempEntity *pTemp = tempents->SpawnTempModel( pModel, vecOrigin, angShell, vecVelocity, pData->lifetime,
			FTENT_GRAVITY | FTENT_ROTATE | FTENT_FADEOUT | FTENT_HITSOUND | FTENT_COLLIDEALL | FTENT_COLLISIONGROUP );
		if ( pTemp )
		{
			pTemp->m_vecTempEntAngVelocity[0] = random->RandomFloat( -512, 511 );
			pTemp->m_vecTempEntAngVelocity[1] = random->RandomFloat( -255, 255 );
			pTemp->m_vecTempEntAngVelocity[2] = random->RandomFloat( -255, 255 );
			pTemp->hitSound = GetShellCasingSound();
			pTemp->m_flSpriteScale = 1.0f;
			pTemp->SetGravity( sv_gravity.GetFloat() * 0.5f );
			pTemp->SetCollisionGroup( COLLISION_GROUP_DEBRIS );
		}
	}
}

void C_BlackMesaBaseWeapon::DoWorldModelMuzzleEffects( void )
{
	if ( m_iMuzzleAttachment >= 0 )
	{
		const char *pszEffect = GetBlackMesaWpnData().m_szMuzzleFlashThirdPerson;
		if ( pszEffect && pszEffect[0] )
		{
			DispatchParticleEffect( pszEffect, PATTACH_POINT_FOLLOW, this, m_iMuzzleAttachment, false );
		}
	}
}

bool C_BlackMesaBaseWeapon::ShouldPredict( void )
{
#ifdef _MSC_VER
	if ( IsPredicted() && C_BasePlayer::IsLocalPlayer( GetOwner() ) )
		return true;

	return false;
#else
	if ( IsPredicted() )
		return C_BasePlayer::IsLocalPlayer( GetOwner() );

	return false;
#endif
}

void C_BlackMesaBaseWeapon::DoViewModelMuzzleEffects( C_BlackMesaViewModel *pViewModel )
{
	int iAttachment = pViewModel->GetMuzzleAttachment();
	if ( iAttachment >= 0 )
	{
		const char *pszEffect = GetBlackMesaWpnData().m_szMuzzleFlashFirstPerson;
		if ( pszEffect && pszEffect[0] )
		{
			DispatchParticleEffect( pszEffect, PATTACH_POINT_FOLLOW, pViewModel, iAttachment, false );
		}
	}

	if ( GetBlackMesaWpnData().m_bEjectBrassOnMuzzleflash && GetBlackMesaWpnData().m_szBrassEjectionModel[0] )
	{
		int iBrassAttachment = pViewModel->GetEjectBrassAttachment();
		if ( iBrassAttachment >= 0 )
		{
			Vector vecOrigin; QAngle angAngles;
			if ( pViewModel->GetAttachment( iBrassAttachment, vecOrigin, angAngles ) )
			{
				EjectShell( vecOrigin, angAngles, 1 );
			}
		}
	}
}

void C_BlackMesaBaseWeapon::CreateMuzzleFlashLight( C_BaseAnimating *pEntity, int iAttachment )
{
	if ( !pEntity || m_iMuzzleAttachment < 0 )
		return;

	Vector vecOrigin;
	Vector vecForward;
	QAngle angAngles;
	pEntity->GetAttachment( iAttachment, vecOrigin, angAngles );

	AngleVectors( angAngles, &vecForward );

	newCodeLight_Point_t *pLight = g_NewRenderer.CreateCodePointLight( 1 );
	if ( !pLight )
		return;

	pLight->m_bActive = true;
	pLight->m_nUnknown34[1] = 0;
	CodeLightSetOrigin( pLight, vecOrigin + vecForward * random->RandomFloat( 1.0f, 4.0f ) );
	pLight->m_vecColor.x = GammaToLinearFullRange( m_MuzzleLightColor.r() / 255.0f );
	pLight->m_vecColor.y = GammaToLinearFullRange( m_MuzzleLightColor.g() / 255.0f );
	pLight->m_vecColor.z = GammaToLinearFullRange( m_MuzzleLightColor.b() / 255.0f );
	pLight->m_flMaxDist = m_flMuzzleLightIntensity;
	CodeLightStyle( pLight ) = m_nMuzzleLightStyle;
	CodeLightDieTime( pLight ) = gpGlobals->curtime + 0.05f;
	pLight->m_flRange = random->RandomFloat( 250.0f, 300.0f );
	g_NewRenderer.AddCodeLight( pLight );
}

float C_BlackMesaBaseWeapon::CalcViewmodelBob( void )
{
	static float bobtime;
	static int lastBobFrame = -1;

	if ( g_pGameRules->IsMultiplayer() )
		return 0.0f;

	C_BlackMesaPlayer *pPlayer = GetBlackMesaPlayer();
	if ( gpGlobals->frametime == 0.0f || !pPlayer )
		return 0.0f;

	// The satchel and its radio draw separately but share the same bob phase.
	if ( lastBobFrame == gpGlobals->framecount )
		return 0.0f;
	lastBobFrame = gpGlobals->framecount;

	float speed = sqrt( pPlayer->GetLocalVelocity().x * pPlayer->GetLocalVelocity().x + pPlayer->GetLocalVelocity().y * pPlayer->GetLocalVelocity().y );
	speed = clamp( speed, -320, 320 );

	float bob_offset = RemapVal( speed, 0, 320, 0.0f, 1.0f );

	bobtime += cl_bobcycle.GetFloat() * gpGlobals->frametime * 100.0f;

	g_verticalBob = sin( bobtime ) * bob_offset * cl_bobup.GetFloat();
	g_lateralBob = sin( bobtime ) * bob_offset * cl_bobside.GetFloat();

	if ( speed < 1.0f || m_flNextPrimaryAttack > gpGlobals->curtime || pPlayer->IsSprinting() )
	{
		bobtime = 0.0f;
		g_verticalBob = 0.0f;
		g_lateralBob = 0.0f;
	}

	return 0.0f;
}

void C_BlackMesaBaseWeapon::EjectShell( const Vector &vecOrigin, const QAngle &angAngles, int nCount )
{
	if ( !GetBlackMesaWpnData().m_szBrassEjectionModel[0] )
		return;

	if ( !cl_weapon_shellbrass_enable.GetBool() )
		return;

	float flLife = cl_weapon_shellbrass_life.GetFloat();
	if ( flLife <= 0.0f )
		return;

	if ( enginetrace->GetPointContents( vecOrigin ) & MASK_SOLID )
		return;

	for ( int i = 0; i < nCount; i++ )
	{
		const model_t *pModel = engine->LoadModel( GetBlackMesaWpnData().m_szBrassEjectionModel );
		if ( !pModel )
			continue;

		Vector vecForward, vecRight, vecUp;
		AngleVectors( angAngles, &vecForward, &vecRight, &vecUp );

		QAngle angShell;
		VectorAngles( -vecUp, angShell );

		Vector vecVelocity = vecForward * random->RandomFloat( 130, 180 ) +
			vecRight * random->RandomFloat( -30, 30 ) +
			vecUp * random->RandomFloat( -30, 30 );

		C_LocalTempEntity *pTemp = tempents->SpawnTempModel( pModel, vecOrigin, angShell, vecVelocity, flLife,
			FTENT_GRAVITY | FTENT_ROTATE | FTENT_FADEOUT | FTENT_HITSOUND | FTENT_COLLIDEALL | FTENT_COLLISIONGROUP );
		if ( pTemp )
		{
			pTemp->m_vecTempEntAngVelocity[0] = random->RandomFloat( -512, 511 );
			pTemp->m_vecTempEntAngVelocity[1] = random->RandomFloat( -255, 255 );
			pTemp->m_vecTempEntAngVelocity[2] = random->RandomFloat( -255, 255 );
			pTemp->hitSound = GetShellCasingSound();
			pTemp->m_flSpriteScale = 1.0f;
			pTemp->SetGravity( 0.4f );
			pTemp->SetCollisionGroup( COLLISION_GROUP_DEBRIS );
		}
	}
}
#endif

#ifndef CLIENT_DLL
void CBlackMesaBaseWeapon::Operator_ForceNPCFire( CBaseCombatCharacter *pOperator, bool bSecondary )
{
	if ( bSecondary )
	{
		SecondaryAttackNPC();
	}
	else
	{
		PrimaryAttackNPC();
	}
}
#endif

#ifndef CLIENT_DLL
void CBlackMesaBaseWeapon::PrimaryAttackNPC( void )
{
#ifndef CLIENT_DLL
	CAI_BaseNPC *pNPC = GetOwner()->MyNPCPointer();
	if ( !pNPC )
		return;

	WeaponSound( SINGLE_NPC );

	Vector vecShootOrigin = pNPC->Weapon_ShootPosition();
	QAngle angShoot;
	Vector vecShootDir = pNPC->GetActualShootTrajectory( vecShootOrigin );
	VectorAngles( vecShootDir, angShoot );

	FireWeaponBullets( pNPC, vecShootOrigin, angShoot, GetWeaponID(), WEAPON_ATTACK_PRIMARY, CBaseEntity::GetPredictionRandomSeed( true ) );

	pNPC->DoMuzzleFlash();

	CSoundEnt::InsertSound( SOUND_COMBAT | SOUND_CONTEXT_GUNFIRE, pNPC->GetAbsOrigin(), SOUNDENT_VOLUME_MACHINEGUN, 0.2f, pNPC, SOUNDENT_CHANNEL_WEAPON, pNPC->GetEnemy() );

	m_iClip1 -= 1;
#endif
}
#endif

const Vector &CBlackMesaBaseWeapon::GetBulletSpread( WeaponAttackMode_t mode ) const
{
	if ( GetBlackMesaPlayer() )
		return GetBlackMesaWpnData().m_Attacks[mode].m_Bullet.m_vecSpread;

	return GetBlackMesaWpnData().m_NPCAttack.m_Bullet.m_vecSpread;
}

float CBlackMesaBaseWeapon::GetFireRate( WeaponAttackMode_t mode ) const
{
	if ( GetBlackMesaPlayer() )
		return GetBlackMesaWpnData().m_Attacks[mode].m_flCycle;

	return GetBlackMesaWpnData().m_NPCAttack.m_flCycle;
}

bool CBlackMesaBaseWeapon::ShouldPlaySprintAnim( void ) const
{
	CBlackMesaPlayer *pPlayer = GetBlackMesaPlayer();
	if ( !pPlayer || m_bInReload || sv_always_run.GetBool() || GetActivity() == ACT_VM_PICKUP )
		return false;

	return pPlayer->IsSprinting();
}

void CBlackMesaBaseWeapon::OnSprintEntered( void )
{
	CBlackMesaPlayer *pPlayer = GetBlackMesaPlayer();
	if ( !pPlayer )
		return;

	SendWeaponAnim( ACT_VM_SPRINT_ENTER );
}

void CBlackMesaBaseWeapon::OnSprintLeaved( void )
{
	CBlackMesaPlayer *pPlayer = GetBlackMesaPlayer();
	if ( !pPlayer )
		return;

	SendWeaponAnim( ACT_VM_SPRINT_LEAVE );
}

#ifndef CLIENT_DLL
bool CBlackMesaBaseWeapon::CanPlayPickupAnimation( void ) const
{
	CBaseEntity *pOwner = GetOwner();
	if ( pOwner && pOwner->IsPlayer() )
	{
		CBlackMesaPlayer *pPlayer = static_cast< CBlackMesaPlayer * >( pOwner );
		if ( pPlayer->GetForcedWeaponDeployID() == GetWeaponID() )
			return true;

		if ( !m_bFirstDeploy )
			return false;

		if ( !g_pGameRules->IsMultiplayer() && !gEvilImpulse101 )
		{
			PlayerPersistentData_t &data = pPlayer->m_persistentData;
			data.NetworkStateChanged();
			int iWeaponID = GetWeaponID();
			bool bPlayed = ( iWeaponID >= 0 && iWeaponID < WEAPON_MAX ) ? data.m_bPlayedWeaponPickup[iWeaponID] : false;
			if ( bPlayed )
				return false;

			if ( GetWeaponID() != WEAPON_HIVEHAND )
				return true;

			if ( V_strnicmp( STRING( gpGlobals->mapname ), "bm_c2a5e", 8 ) == 0 )
				return true;
		}
	}

	return false;
#line 545
}
#endif

bool CBlackMesaBaseWeapon::Ready( void )
{
#ifdef _MSC_VER
	if ( m_bIsLowered )
		return ToggleLowered();

	return false;
#else
	if ( !m_bIsLowered )
		return false;

	return ToggleLowered();
#endif
}

bool CBlackMesaBaseWeapon::Lower( void )
{
	if ( CanLower() && !m_bIsLowered )
		return ToggleLowered();

	return false;
}

void CBlackMesaBaseWeapon::AddViewKick( WeaponAttackMode_t mode, float flScale )
{
	CBlackMesaPlayer *pPlayer = GetBlackMesaPlayer();
	if ( !pPlayer )
		return;

	const Vector *pSnap = &GetBlackMesaWpnData().m_Attacks[mode].m_Recoil.m_vecMinSnapAngles;
	const Vector *pOffset = &GetBlackMesaWpnData().m_Attacks[mode].m_Recoil.m_vecMinPunchOffset;
	const Vector *pPunch = &GetBlackMesaWpnData().m_Attacks[mode].m_Recoil.m_vecMinPunchAngles;

	QAngle angPunch;
	angPunch.x = SharedRandomFloat( "PunchPitch", pPunch[0].x, pPunch[1].x ) * flScale;
	angPunch.y = SharedRandomFloat( "PunchYaw", pPunch[0].y, pPunch[1].y ) * flScale;
	angPunch.z = SharedRandomFloat( "PunchRoll", pPunch[0].z, pPunch[1].z ) * flScale;

	QAngle angSnap;
	angSnap.x = SharedRandomFloat( "SnapPitch", pSnap[0].x, pSnap[1].x ) * flScale;
	angSnap.y = SharedRandomFloat( "SnapYaw", pSnap[0].y, pSnap[1].y ) * flScale;
	angSnap.z = 0.0f;

	Vector vecOffset;
	vecOffset.x = SharedRandomFloat( "OffsetForward", pOffset[0].x, pOffset[1].x ) * flScale;
	vecOffset.y = SharedRandomFloat( "OffsetRight", pOffset[0].y, pOffset[1].y ) * flScale;
	vecOffset.z = SharedRandomFloat( "OffsetUp", pOffset[0].z, pOffset[1].z ) * flScale;

	pPlayer->IncrementRecoil( angPunch, angSnap, vecOffset );
}

#ifdef CLIENT_DLL
extern ConVar muzzleflash_light;

void C_BlackMesaBaseWeapon::ProcessMuzzleFlashEvent( void )
{
	if ( !GetOwner() )
		return;

	bool bDynamicLight = muzzleflash_light.GetBool() && ( !GetOwner()->IsNPC() || !GetOwner()->HasSpawnFlags( 0x80000 ) );

	if ( GetOwner() != GetLocalOrObservedOrChasedPlayer() || C_BasePlayer::ShouldDrawLocalPlayer() )
	{
		DoWorldModelMuzzleEffects();
		if ( bDynamicLight )
		{
			CreateMuzzleFlashLight( this, m_iMuzzleAttachment );
		}

		return;
	}

	C_BlackMesaViewModel *pViewModel = GetBlackMesaViewModel( 0 );
	if ( !pViewModel )
		return;

	DoViewModelMuzzleEffects( pViewModel );
	if ( bDynamicLight )
	{
		CreateMuzzleFlashLight( pViewModel, pViewModel->GetMuzzleAttachment() );
	}
}

void C_BlackMesaBaseWeapon::DrawCrosshair( void )
{
	C_BlackMesaPlayer *pPlayer = GetBlackMesaPlayer();
	if ( !pPlayer )
		return;

	WeaponAttackMode_t mode = GetCurrentAttackMode();
	const Vector &vecSpread = GetBulletSpread( mode );
#ifdef _MSC_VER
	float flSpreadX = vecSpread.x;
	int iSpreadX = std::floor( RAD2DEG( ::asin( (double)flSpreadX ) ) * ScreenWidth() / pPlayer->GetDefaultFOV() + 0.5f );
	float flSpreadY = vecSpread.y;
	int iSpreadY = std::floor( RAD2DEG( ::asin( (double)flSpreadY ) ) * ScreenWidth() / pPlayer->GetDefaultFOV() + 0.5f );
#else
	int iSpreadX = std::floor( ScreenWidth() * RAD2DEG( asin( vecSpread.x ) ) / pPlayer->GetDefaultFOV() + 0.5f );
	int iSpreadY = std::floor( ScreenWidth() * RAD2DEG( asin( vecSpread.y ) ) / pPlayer->GetDefaultFOV() + 0.5f );
#endif
	int iLength = MIN( XRES( 3 ), YRES( 3 ) );
	int iCenterX = ScreenWidth() / 2;
	int iCenterY = ScreenHeight() / 2;

	for ( int i = 0; i < 360; i += 90 )
	{
#ifdef _MSC_VER
		float flCos = cos( DEG2RAD( i ) );
		float flSin = sin( DEG2RAD( i ) );
		int x0 = std::floor( iSpreadX * flCos + iCenterX + 0.5f );
		int y0 = std::floor( iSpreadY * flSin + iCenterY + 0.5f );
		int x1 = std::floor( ( iSpreadX + iLength ) * flCos + iCenterX + 0.5f );
		int y1 = std::floor( ( iSpreadY + iLength ) * flSin + iCenterY + 0.5f );
#else
		float flSin = sin( DEG2RAD( i ) );
		float flCos = cos( DEG2RAD( i ) );
		int x0 = std::floor( iSpreadX * flCos + ( iCenterX + 0.5f ) );
		int y0 = std::floor( iSpreadY * flSin + ( iCenterY + 0.5f ) );
		int x1 = std::floor( ( iSpreadX + iLength ) * flCos + ( iCenterX + 0.5f ) );
		int y1 = std::floor( ( iSpreadY + iLength ) * flSin + ( iCenterY + 0.5f ) );
#endif
		vgui::surface()->DrawLine( x0, y0, x1, y1 );
	}
}
#endif

CBlackMesaBaseWeapon::CBlackMesaBaseWeapon()
{
	if ( IsPredicted() )
	{
		SetPredictionEligible( true );
	}

	m_flNextFidget = 0.0f;
	m_bReleasedAttack1Button = false;
	m_bReleasedAttack2Button = false;
	m_bHoldingAttack1Button = false;
	m_bHoldingAttack2Button = false;
#ifdef CLIENT_DLL
	m_iMuzzleAttachment = -1;
#else
	m_bFirstDeploy = true;
	m_bIsLowered = false;
#endif
#ifdef CLIENT_DLL
	m_MuzzleLightColor = Color( 0, 0, 0, 0 );
	m_flMuzzleLightIntensity = 0.0f;
	m_nMuzzleLightStyle = 0;
	m_bIsLowered = false;
#endif
}

bool CBlackMesaBaseWeapon::IsActivityAvailable( Activity activity )
{
	return SelectWeightedSequence( activity ) != ACTIVITY_NOT_AVAILABLE;
}

#ifdef CLIENT_DLL
FORCEINLINE int CBlackMesaBaseWeapon::GetMuzzleAttachmentIndexInline( void ) const
{
	if ( C_BlackMesaPlayer *pPlayer = GetBlackMesaPlayer() )
	{
		if ( IsLocalOrObservedPlayer( pPlayer ) )
		{
			C_BlackMesaViewModel *pViewModel = GetBlackMesaViewModel( 0 );
			return pViewModel ? pViewModel->GetMuzzleAttachment() : m_iMuzzleAttachment;
		}
	}
	return m_iMuzzleAttachment;
}
#endif

int CBlackMesaBaseWeapon::GetMuzzleAttachmentIndex( void ) const
{
#ifdef CLIENT_DLL
	return GetMuzzleAttachmentIndexInline();
#line 708
#else
	return m_iMuzzleAttachment;
#endif
}

void CBlackMesaBaseWeapon::ResetFidgetTime( void )
{
	m_flNextFidget = gpGlobals->curtime + RandomFloat( 10.0f, 25.0f );
}

bool CBlackMesaBaseWeapon::ShouldFidget( void )
{
	if ( SelectWeightedSequence( ACT_VM_FIDGET ) == ACTIVITY_NOT_AVAILABLE )
		return false;

	if ( GetActivity() == ACT_VM_IDLE_LOWERED || GetActivity() == ACT_VM_IDLE_TO_LOWERED )
	{
		ResetFidgetTime();
		return false;
	}

	if ( m_flNextFidget <= gpGlobals->curtime )
	{
		ResetFidgetTime();
		return true;
	}

	return false;
}

CBlackMesaPlayer *CBlackMesaBaseWeapon::GetBlackMesaPlayer( void ) const
{
	CBaseCombatCharacter *pOwner = GetOwner();
	if ( !pOwner || !pOwner->IsPlayer() )
		return NULL;

	return static_cast< CBlackMesaPlayer * >( pOwner );
}

CBlackMesaViewModel *CBlackMesaBaseWeapon::GetBlackMesaViewModel( int iViewModel ) const
{
	CBlackMesaPlayer *pPlayer = GetBlackMesaPlayer();
	if ( pPlayer )
		return pPlayer->GetBlackMesaViewModel( iViewModel );

	return NULL;
}

void CBlackMesaBaseWeapon::SetViewmodelVisible( int iViewModel, bool bVisible )
{
	CBlackMesaViewModel *pViewModel = GetBlackMesaViewModel( iViewModel );
	if ( !pViewModel )
		return;

	if ( bVisible )
	{
		pViewModel->RemoveEffects( EF_NODRAW );
	}
	else
	{
		pViewModel->AddEffects( EF_NODRAW );
	}
}

void CBlackMesaBaseWeapon::SetNextPrimaryAttack( float flTime, bool bOnlyIfLater )
{
	if ( bOnlyIfLater )
	{
		m_flNextPrimaryAttack = MAX( flTime, m_flNextPrimaryAttack );
	}
	else
	{
		m_flNextPrimaryAttack = flTime;
	}
}

void CBlackMesaBaseWeapon::SetNextSecondaryAttack( float flTime, bool bOnlyIfLater )
{
	if ( bOnlyIfLater )
	{
		m_flNextSecondaryAttack = MAX( flTime, m_flNextSecondaryAttack );
	}
	else
	{
		m_flNextSecondaryAttack = flTime;
	}
}

void CBlackMesaBaseWeapon::WeaponPerformShotTrace( trace_t &tr, int iMask, int iCollisionGroup )
{
	CBlackMesaPlayer *pPlayer = GetBlackMesaPlayer();
	if ( !pPlayer )
		return;

	Vector vecSrc = pPlayer->EyePosition();
	QAngle angAiming;
	pPlayer->GetAimAngles( angAiming );

	Vector vecForward;
	AngleVectors( angAiming, &vecForward, NULL, NULL );

	CTraceFilterSkipTwoEntities filter( pPlayer, this, iCollisionGroup );
	UTIL_TraceLine( vecSrc, vecSrc + vecForward * MAX_TRACE_LENGTH, iMask, &filter, &tr );
}

void CBlackMesaBaseWeapon::WeaponPerformShotTraceHull( trace_t &tr, const Vector &vecMins, const Vector &vecMaxs, int iMask, int iCollisionGroup )
{
	CBlackMesaPlayer *pPlayer = GetBlackMesaPlayer();
	if ( !pPlayer )
		return;

	Vector vecSrc = pPlayer->EyePosition();
	QAngle angAiming;
	pPlayer->GetAimAngles( angAiming );

	Vector vecForward;
	AngleVectors( angAiming, &vecForward, NULL, NULL );

	CTraceFilterSkipTwoEntities filter( pPlayer, this, iCollisionGroup );
	UTIL_TraceHull( vecSrc, vecSrc + vecForward * MAX_TRACE_LENGTH, vecMins, vecMaxs, iMask, &filter, &tr );
}

bool CBlackMesaBaseWeapon::ToggleLowered( void )
{
	if ( SelectWeightedSequence( ACT_VM_IDLE_LOWERED ) == ACTIVITY_NOT_AVAILABLE )
		return false;

	m_bIsLowered = !m_bIsLowered;

	if ( m_bIsLowered )
	{
		if ( GetActivity() == GetIdleActivity() )
		{
			SendWeaponAnim( ACT_VM_IDLE_LOWERED );
		}
	}
	else if ( GetActivity() == ACT_VM_IDLE_LOWERED )
	{
		SendWeaponAnim( GetIdleActivity() );
	}

	return true;
}

bool CBlackMesaBaseWeapon::IsLowered( void ) const
{
	return m_bIsLowered;
}

void CBlackMesaBaseWeapon::OnPickedUp( CBaseCombatCharacter *pNewOwner )
{
	BaseClass::OnPickedUp( pNewOwner );

	if ( ForceWeaponSwitch() )
	{
		pNewOwner->Weapon_Switch( this );
	}
}

void CBlackMesaBaseWeapon::Precache( void )
{
	BaseClass::Precache();

	if ( GetBlackMesaWpnData().m_szMuzzleFlashThirdPerson[0] )
	{
		PrecacheParticleSystem( GetBlackMesaWpnData().m_szMuzzleFlashThirdPerson );
	}

	if ( GetBlackMesaWpnData().m_szMuzzleFlashFirstPerson[0] )
	{
		PrecacheParticleSystem( GetBlackMesaWpnData().m_szMuzzleFlashFirstPerson );
	}

	if ( GetBlackMesaWpnData().m_szTracer[0] )
	{
		PrecacheParticleSystem( GetBlackMesaWpnData().m_szTracer );
	}

	if ( GetBlackMesaWpnData().m_szBrassEjectionModel )
	{
		PrecacheModel( GetBlackMesaWpnData().m_szBrassEjectionModel );
	}

	PrecacheParticleSystem( "blood_impact_red_02" );
	PrecacheParticleSystem( "blood_HEV_01" );
}

void CBlackMesaBaseWeapon::Spawn( void )
{
	BaseClass::Spawn();

#ifdef CLIENT_DLL
	int iWeaponID = GetWeaponID();
	if ( iWeaponID == WEAPON_357 )
	{
		g_NewRenderer.GetLightPreset( "WeaponFlash.357", (color32 *)&m_MuzzleLightColor, &m_flMuzzleLightIntensity, &m_nMuzzleLightStyle );
	}
	else if ( iWeaponID == WEAPON_GLOCK )
	{
		g_NewRenderer.GetLightPreset( "WeaponFlash.GLOCK", (color32 *)&m_MuzzleLightColor, &m_flMuzzleLightIntensity, &m_nMuzzleLightStyle );
	}
	else if ( iWeaponID == WEAPON_HIVEHAND )
	{
		g_NewRenderer.GetLightPreset( "WeaponFlash.HIVEHAND", (color32 *)&m_MuzzleLightColor, &m_flMuzzleLightIntensity, &m_nMuzzleLightStyle );
	}
	else if ( iWeaponID == WEAPON_MP5 )
	{
		g_NewRenderer.GetLightPreset( "WeaponFlash.MP5", (color32 *)&m_MuzzleLightColor, &m_flMuzzleLightIntensity, &m_nMuzzleLightStyle );
	}
	else if ( iWeaponID == WEAPON_RPG )
	{
		g_NewRenderer.GetLightPreset( "WeaponFlash.RPG", (color32 *)&m_MuzzleLightColor, &m_flMuzzleLightIntensity, &m_nMuzzleLightStyle );
	}
	else if ( iWeaponID == WEAPON_SHOTGUN )
	{
		g_NewRenderer.GetLightPreset( "WeaponFlash.SHOTGUN", (color32 *)&m_MuzzleLightColor, &m_flMuzzleLightIntensity, &m_nMuzzleLightStyle );
	}
	else if ( iWeaponID == WEAPON_ASSASSIN_GLOCK )
	{
		g_NewRenderer.GetLightPreset( "WeaponFlash.ASSASSIN_GLOCK", (color32 *)&m_MuzzleLightColor, &m_flMuzzleLightIntensity, &m_nMuzzleLightStyle );
	}
	else
	{
		m_MuzzleLightColor = Color( 0, 0, 0, 0 );
		m_flMuzzleLightIntensity = 0.0f;
		m_nMuzzleLightStyle = 0;
	}
#else
	m_iMuzzleAttachment = LookupAttachment( "muzzle" );
#endif
}

void CBlackMesaBaseWeapon::Equip( CBaseCombatCharacter *pOwner )
{
	BaseClass::Equip( pOwner );

#ifndef CLIENT_DLL
	IGameEvent *event = gameeventmanager->CreateEvent( "weapon_pickup" );
	if ( event )
	{
		CBasePlayer *pPlayer = ToBasePlayer( pOwner );
		event->SetInt( "userid", pPlayer ? pPlayer->GetUserID() : 0 );
		event->SetInt( "weaponid", GetWeaponID() );
		gameeventmanager->FireEvent( event );
	}
#endif
}

bool CBlackMesaBaseWeapon::Deploy( void )
{
#ifdef CLIENT_DLL
	CBlackMesaPlayer *pPlayer = ToBlackMesaPlayer( GetOwner() );
	if ( !pPlayer )
		return false;

	ResetFidgetTime();
	m_bReleasedAttack1Button = !( pPlayer->m_nButtons & IN_ATTACK );
	m_bReleasedAttack2Button = !( pPlayer->m_nButtons & IN_ATTACK2 );
	m_bHoldingAttack1Button = false;
	m_bHoldingAttack2Button = false;
	m_bIsLowered = false;

	bool bRet = BaseClass::Deploy();
	if ( bRet )
	{
		if ( pPlayer->IsWeaponLowered() )
		{
			Lower();
		}
	}
	return bRet;
#else
	CBlackMesaPlayer *pPlayer = ToBlackMesaPlayer( GetOwner() );
	if ( !pPlayer )
		return false;

	ResetFidgetTime();
	m_bReleasedAttack1Button = !( pPlayer->m_nButtons & IN_ATTACK );
	m_bReleasedAttack2Button = !( pPlayer->m_nButtons & IN_ATTACK2 );
	m_bHoldingAttack1Button = false;
	m_bHoldingAttack2Button = false;
	m_bIsLowered = false;

	bool bRet = BaseClass::Deploy();
	if ( bRet )
	{
		if ( pPlayer->IsWeaponLowered() )
		{
			Lower();
		}
	}

	if ( CanPlayPickupAnimation() )
	{
		float flNextAttack = gpGlobals->curtime + 0.1;
		SetNextPrimaryAttack( flNextAttack, false );
		SetNextSecondaryAttack( flNextAttack, false );

		CBlackMesaPlayer *pOwner = ToBlackMesaPlayer( GetOwner() );
		pOwner->m_flNextAttack = flNextAttack;

#ifdef _MSC_VER
#ifdef _MSC_VER
		PlayerPersistentData_t &persistentData = pOwner->m_persistentData;
		persistentData.NetworkStateChanged();
		BMWeaponID iWeaponID = (BMWeaponID)GetWeaponID();
		if ( iWeaponID >= 0 && iWeaponID <= WEAPON_MAX - 1 )
			persistentData.m_bPlayedWeaponPickup[iWeaponID] = true;
#else
		BMWeaponID iWeaponID = (BMWeaponID)GetWeaponID();
		PlayerPersistentData_t &persistentData = pOwner->m_persistentData;
		persistentData.NetworkStateChanged();
		if ( iWeaponID < WEAPON_MAX )
			persistentData.m_bPlayedWeaponPickup[iWeaponID] = true;
#endif
#else
		BMWeaponID iWeaponID = (BMWeaponID)GetWeaponID();
		PlayerPersistentData_t &persistentData = pOwner->m_persistentData;
		persistentData.NetworkStateChanged();
		if ( iWeaponID < WEAPON_MAX )
			persistentData.m_bPlayedWeaponPickup[iWeaponID] = true;
#endif
	}

	m_bFirstDeploy = false;
	return bRet;
#line 1014
#endif
}

bool CBlackMesaBaseWeapon::Holster( CBaseCombatWeapon *pSwitchingTo )
{
	return BaseClass::Holster( pSwitchingTo );
}

bool CBlackMesaBaseWeapon::Reload( void )
{
#ifdef CLIENT_DLL
	if ( BaseClass::Reload() )
	{
		CBlackMesaPlayer *pPlayer = GetBlackMesaPlayer();
		if ( pPlayer )
		{
			pPlayer->DoAnimationEvent( PLAYERANIMEVENT_ATTACK_SECONDARY );
		}

		WeaponSound( RELOAD );

		return true;
	}

	return false;
#else
	if ( BaseClass::Reload() )
	{
		CBlackMesaPlayer *pPlayer = GetBlackMesaPlayer();
		if ( pPlayer )
		{
			pPlayer->DoAnimationEvent( PLAYERANIMEVENT_ATTACK_SECONDARY );
		}

		WeaponSound( RELOAD );

		return true;
	}

	return false;
#endif
}

void CBlackMesaBaseWeapon::UpdateButtons( void )
{
	CBlackMesaPlayer *pPlayer = GetBlackMesaPlayer();
	if ( !pPlayer )
		return;

#ifdef CLIENT_DLL
	m_bReleasedAttack1Button = m_bReleasedAttack1Button || !( pPlayer->m_nButtons & IN_ATTACK );
	m_bReleasedAttack2Button = m_bReleasedAttack2Button || !( pPlayer->m_nButtons & IN_ATTACK2 );
	m_bHoldingAttack1Button = m_bHoldingAttack1Button && ( pPlayer->m_nButtons & IN_ATTACK );
	m_bHoldingAttack2Button = m_bHoldingAttack2Button && ( pPlayer->m_nButtons & IN_ATTACK2 );
#else
	if ( !m_bReleasedAttack1Button && !( pPlayer->m_nButtons & IN_ATTACK ) )
		m_bReleasedAttack1Button = true;

	if ( !m_bReleasedAttack2Button && !( pPlayer->m_nButtons & IN_ATTACK2 ) )
		m_bReleasedAttack2Button = true;

	if ( m_bHoldingAttack1Button && !( pPlayer->m_nButtons & IN_ATTACK ) )
		m_bHoldingAttack1Button = false;

	if ( m_bHoldingAttack2Button && !( pPlayer->m_nButtons & IN_ATTACK2 ) )
		m_bHoldingAttack2Button = false;
#endif
}

void CBlackMesaBaseWeapon::SendWeaponAnimResetAttack( Activity activity, float flRate )
{
	if ( !BaseClass::SendWeaponAnim( activity ) )
		return;

	if ( flRate <= 0.0f )
		flRate = SequenceDuration();

	SetNextPrimaryAttack( gpGlobals->curtime + flRate, false );
	SetNextSecondaryAttack( gpGlobals->curtime + flRate, false );
	SetWeaponIdleTime( m_flNextPrimaryAttack );
	ResetFidgetTime();
}

void CBlackMesaBaseWeapon::ItemPreFrame( void )
{
	CBlackMesaPlayer *pPlayer = GetBlackMesaPlayer();
	if ( pPlayer )
	{
		if ( pPlayer->m_nButtons & IN_ZOOM )
		{
			if ( IsWeaponVisible() )
			{
				pPlayer->m_nButtons &= ( InIronsights() && !InIronsightTransition() ) ? ~IN_ATTACK : ~( IN_ATTACK | IN_ATTACK2 );
			}
		}
	}

	BaseClass::ItemPreFrame();
}

void CBlackMesaBaseWeapon::ItemPostFrame( void )
{
	CBlackMesaPlayer *pPlayer = GetBlackMesaPlayer();
	if ( pPlayer )
	{
		if ( pPlayer->m_nButtons )
		{
			ResetFidgetTime();
		}

		UpdateButtons();
	}

	BaseClass::ItemPostFrame();
}

void CBlackMesaBaseWeapon::ItemBusyFrame( void )
{
	BaseClass::ItemBusyFrame();
	UpdateButtons();
}

static bool TracerEffectsUnderLimit( int iType )
{
	if ( fabs( gpGlobals->curtime - s_flEffectsFrameTime[iType] ) > 0.07 )
	{
		s_flEffectsFrameTime[iType] = gpGlobals->curtime;
		s_numEffectsThisFrame[iType] = 0;
	}
	return ++s_numEffectsThisFrame[iType] <= s_pTracerLimitConVars[iType]->GetInt();
}

void CBlackMesaBaseWeapon::MakeTracer( const Vector &vecTracerSrc, const trace_t &tr, int iTracerType )
{
	if ( !GetBlackMesaWpnData().m_szTracer[0] )
		return;

#ifdef CLIENT_DLL
	C_BlackMesaPlayer *pPlayer = GetBlackMesaPlayer();
	if ( ( pPlayer && !IsLocalOrObservedPlayer( pPlayer ) ) || !GetOwner() )
#else
	if ( !GetOwner() )
#endif
	{
		BaseClass::MakeTracer( vecTracerSrc, tr, iTracerType );
		return;
	}

	if ( !TracerEffectsUnderLimit( 0 ) )
		return;

#ifdef CLIENT_DLL
	Vector vecStart = vecTracerSrc;
	int iEntIndex = entindex();
	C_BlackMesaPlayer *pOwner = GetBlackMesaPlayer();
	if ( pOwner && IsLocalOrObservedPlayer( pOwner ) )
	{
		C_BlackMesaViewModel *pViewModel = GetBlackMesaViewModel( 0 );
		if ( pViewModel )
		{
			iEntIndex = pViewModel->entindex();
		}
	}

#ifdef _MSC_VER
	int iAttachment = GetMuzzleAttachmentIndex();
#else
	int iAttachment = GetMuzzleAttachmentIndexInline();
#endif
	UTIL_ParticleTracer( GetBlackMesaWpnData().m_szTracer, vecStart, tr.endpos, iEntIndex, iAttachment, true );
#line 1161
#else
	Vector vecStart = vecTracerSrc;
#ifdef _MSC_VER
	UTIL_ParticleTracer( GetBlackMesaWpnData().m_szTracer, vecStart, tr.endpos, entindex(), m_iMuzzleAttachment, true );
#else
	int iEntIndex = entindex();
	UTIL_ParticleTracer( GetBlackMesaWpnData().m_szTracer, vecStart, tr.endpos, iEntIndex, m_iMuzzleAttachment, true );
#endif
#endif
}

#ifdef CLIENT_DLL
ShadowType_t C_BlackMesaBaseWeapon::ShadowCastType( void )
{
	if ( IsEffectActive( EF_NODRAW | EF_NOSHADOW ) || m_iState != WEAPON_IS_ACTIVE )
		return SHADOWS_NONE;

	return BaseClass::ShadowCastType();
}

CStudioHdr *C_BlackMesaBaseWeapon::OnNewModel( void )
{
	CStudioHdr *hdr = BaseClass::OnNewModel();
	m_iMuzzleAttachment = LookupAttachment( "muzzle" );
	return hdr;
}

void C_BlackMesaBaseWeapon::OnDataChanged( DataUpdateType_t type )
{
	BaseClass::OnDataChanged( type );

	if ( GetPredictable() && !ShouldPredict() )
		ShutdownPredictable();
}
#endif

void CBlackMesaBaseWeapon::FireBullet( WeaponAttackMode_t mode )
{
	if ( UsesClipsForAmmo1() && !m_iClip1 )
	{
		Reload();
		return;
	}

	CBlackMesaPlayer *pPlayer = ToBlackMesaPlayer( GetOwner() );
	if ( !pPlayer )
		return;

	SetHoldingAttackButton( mode );

	pPlayer->DoMuzzleFlash();
	SendWeaponAnim( GetPrimaryAttackActivity() );
	pPlayer->DoAnimationEvent( PLAYERANIMEVENT_ATTACK_PRIMARY );
	pPlayer->SetAnimation( PLAYER_ATTACK1 );

	Vector vecSrc = pPlayer->Weapon_ShootPosition();
	QAngle angAim;
	pPlayer->GetAimAngles( angAim );

	float flFireRate = GetFireRate( mode );
	int nShots = 0;
	if ( flFireRate > 0.0f )
	{
		if ( gpGlobals->curtime - m_flNextPrimaryAttack > gpGlobals->frametime )
			m_flNextPrimaryAttack = gpGlobals->curtime - gpGlobals->frametime;

		while ( m_flNextPrimaryAttack <= gpGlobals->curtime )
		{
			WeaponSound( SINGLE, m_flNextPrimaryAttack );
			m_flNextPrimaryAttack = m_flNextPrimaryAttack + flFireRate;
			nShots++;
			FireWeaponBullets( pPlayer, vecSrc, angAim, GetWeaponID(), mode, CBaseEntity::GetPredictionRandomSeed( true ) );
		}
	}
	else
	{
		nShots = 1;
		FireWeaponBullets( pPlayer, vecSrc, angAim, GetWeaponID(), mode, CBaseEntity::GetPredictionRandomSeed( true ) );
	}

	if ( UsesClipsForAmmo1() )
	{
		nShots = MIN( nShots, m_iClip1 );
		m_iClip1 -= nShots;
	}
	else
	{
		nShots = MIN( nShots, pPlayer->GetAmmoCount( m_iPrimaryAmmoType ) );
		pPlayer->RemoveAmmo( nShots, m_iPrimaryAmmoType );
	}

	if ( !m_iClip1 && pPlayer->GetAmmoCount( m_iPrimaryAmmoType ) <= 0 )
	{
		pPlayer->SetSuitUpdate( "!HEV_AMO0", FALSE, 0 );
	}

	AddViewKick( mode, 1.0f );
#ifndef CLIENT_DLL
	pPlayer->OnMyWeaponFired( this );
#endif
}

#ifdef CLIENT_DLL
bool C_BlackMesaBaseWeapon::OnFireEvent( C_BaseViewModel *pViewModel, const Vector &origin, const QAngle &angles, int event, const char *options )
{
	if ( event == 21 )
	{
		ProcessMuzzleFlashEvent();
		return true;
	}
	else if ( event == 44 )
	{
		C_BlackMesaViewModel *pBlackMesaViewModel = dynamic_cast< C_BlackMesaViewModel * >( pViewModel );
		if ( pBlackMesaViewModel && GetBlackMesaWpnData().m_szBrassEjectionModel[0] && pBlackMesaViewModel->GetEjectBrassAttachment() >= 0 )
		{
			Vector vecOrigin;
			QAngle angAngles;
			if ( !pBlackMesaViewModel->GetAttachment( pBlackMesaViewModel->GetEjectBrassAttachment(), vecOrigin, angAngles ) )
			{
				C_BlackMesaPlayer *pPlayer = GetBlackMesaPlayer();
				if ( pPlayer )
				{
					vecOrigin = pPlayer->EyePosition();
					angAngles = pPlayer->EyeAngles();

					Vector vecForward, vecRight, vecUp;
					AngleVectors( angAngles, &vecForward, &vecRight, &vecUp );
					vecOrigin -= vecForward * 4.0f + vecUp * 16.0f + vecRight * 8.0f;
				}
			}

			EjectShell( vecOrigin, angAngles, atoi( options ) );
		}
		return true;
	}
	else if ( event == 46 )
	{
		C_BlackMesaViewModel *pBlackMesaViewModel = dynamic_cast< C_BlackMesaViewModel * >( pViewModel );
		if ( pBlackMesaViewModel && GetBlackMesaWpnData().m_szBrassEjectionModel[0] && pBlackMesaViewModel->GetEjectBrassAttachment() >= 0 )
		{
			Vector vecOrigin;
			QAngle angAngles;
			if ( pViewModel->GetAttachment( pBlackMesaViewModel->GetEjectBrassAttachment(), vecOrigin, angAngles ) )
			{
				EjectBrass( vecOrigin, angAngles, options );
			}
		}
		return true;
	}

	return false;
}
#endif

#ifndef CLIENT_DLL
void CBlackMesaBaseWeapon::Operator_HandleAnimEvent( animevent_t *pEvent, CBaseCombatCharacter *pOperator )
{
	if ( pEvent->type & AE_TYPE_NEWEVENTSYSTEM )
	{
		switch ( pEvent->Event() )
		{
		case AE_CL_ENABLE_BODYGROUP:
			{
				CBlackMesaPlayer *pPlayer = ToBlackMesaPlayer( GetOwner() );
				if ( pPlayer )
				{
					CBlackMesaViewModel *pViewModel = pPlayer->GetBlackMesaViewModel( 0 );
					if ( pViewModel )
					{
						int iBodygroup = pViewModel->FindBodygroupByName( pEvent->options );
						if ( iBodygroup >= 0 )
							pViewModel->SetBodygroup( iBodygroup, 1 );
					}
				}
				return;
			}

		case AE_CL_DISABLE_BODYGROUP:
			{
				CBlackMesaPlayer *pPlayer = ToBlackMesaPlayer( GetOwner() );
				if ( pPlayer )
				{
					CBlackMesaViewModel *pViewModel = pPlayer->GetBlackMesaViewModel( 0 );
					if ( pViewModel )
					{
						int iBodygroup = pViewModel->FindBodygroupByName( pEvent->options );
						if ( iBodygroup >= 0 )
							pViewModel->SetBodygroup( iBodygroup, 0 );
					}
				}
				return;
			}
		default:
			BaseClass::Operator_HandleAnimEvent( pEvent, pOperator );
			return;
		}
	}
	else
	{
		switch ( pEvent->event )
		{
		default:
			BaseClass::Operator_HandleAnimEvent( pEvent, pOperator );
			break;
		case 3110:
			if ( sv_reload_point_enabled.GetBool() )
			{
				bool bValid = false;
				switch ( GetWeaponID() )
				{
				case WEAPON_357:
				case WEAPON_CROSSBOW:
				case WEAPON_GLOCK:
				case WEAPON_MP5:
					bValid = true;
					break;
				default:
					break;
				}

				if ( bValid )
				{
					FinishReload();
					m_flNextPrimaryAttack = gpGlobals->curtime;
					m_flNextSecondaryAttack = gpGlobals->curtime;
					m_bInReload = false;
					CBlackMesaPlayer *pPlayer = ToBlackMesaPlayer( GetOwner() );
					pPlayer->SetNextAttack( gpGlobals->curtime );
				}
			}
			break;
		}
	}
#line 1375
}
#endif

void CBlackMesaBaseWeapon::WeaponSound( WeaponSound_t sound_type, float soundtime, bool bSkipPrediction )
{
	BaseClass::WeaponSound( sound_type, soundtime, bSkipPrediction );
}

bool CBlackMesaBaseWeapon::Using3DScope( void ) const
{
	return false;
}

bool CBlackMesaBaseWeapon::Has3DScope( void ) const
{
	return false;
}

bool CBlackMesaBaseWeapon::InIronsights( void ) const
{
	return false;
}

bool CBlackMesaBaseWeapon::InIronsightsScopePostprocess( void ) const
{
	return false;
}

bool CBlackMesaBaseWeapon::InIronsightTransition( void ) const
{
	return false;
}

float CBlackMesaBaseWeapon::GetIronsightTransitionDuration( void ) const
{
	return 0.0f;
}

float CBlackMesaBaseWeapon::GetIronsightTransitionRemainingTime( void ) const
{
	return 0.0f;
}

float CBlackMesaBaseWeapon::GetMeleeDamage( WeaponAttackMode_t mode ) const
{
	return 0.0f;
}

float CBlackMesaBaseWeapon::GetMeleeRange( WeaponAttackMode_t mode ) const
{
	return 0.0f;
}

float CBlackMesaBaseWeapon::GetMeleeForce( WeaponAttackMode_t mode ) const
{
	return 0.0f;
}

#ifndef CLIENT_DLL
float CBlackMesaBaseWeapon::GetShotSoundRadius( void )
{
	return 200.0f;
}

float CBlackMesaBaseWeapon::GetImpactSoundRadius( void )
{
	return 64.0f;
}
#endif

WeaponAttackMode_t CBlackMesaBaseWeapon::GetCurrentAttackMode( void ) const
{
	return m_bHoldingAttack2Button ? WEAPON_ATTACK_SECONDARY : WEAPON_ATTACK_PRIMARY;
}

int CBlackMesaBaseWeapon::GetSubType( void )
{
	return 0;
}
