//========= Copyright Crowbar Collective, All rights reserved. ============//
//
// Purpose: Conveyor belt that pushes physics objects with a motion controller
//
//=============================================================================//

#include "cbase.h"
#include "vphysics/friction.h"
#include "physics.h"
#include "physics_saverestore.h"

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

#define SF_CONVEYOR_ACTIVE	0x0001

class CFuncConveyor : public CBaseEntity, public IMotionEvent
{
public:
	DECLARE_CLASS( CFuncConveyor, CBaseEntity );
	DECLARE_DATADESC();

	CFuncConveyor() : m_flSpeed( 35.0f ) { }

	virtual void Spawn( void );
	virtual bool CreateVPhysics( void );
	virtual void StartTouch( CBaseEntity *pOther );
	virtual void EndTouch( CBaseEntity *pOther );
	virtual void GetGroundVelocityToApply( Vector &vecGroundVel );

	// IMotionEvent
	virtual simresult_e Simulate( IPhysicsMotionController *pController, IPhysicsObject *pObject, float deltaTime, Vector &linear, AngularImpulse &angular );

	void InputActivate( inputdata_t &inputdata );
	void InputDeactivate( inputdata_t &inputdata );
	void InputReverseDirection( inputdata_t &inputdata );
	void InputToggle( inputdata_t &inputdata );

private:
	float m_flSpeed;
	QAngle m_angDirection;
	IPhysicsMotionController *m_pController;
};

LINK_ENTITY_TO_CLASS( func_conveyor_bms, CFuncConveyor );
LINK_ENTITY_TO_CLASS( func_conveyor, CFuncConveyor );

BEGIN_DATADESC( CFuncConveyor )
	DEFINE_KEYFIELD( m_angDirection, FIELD_VECTOR, "Direction" ),
	DEFINE_KEYFIELD( m_flSpeed, FIELD_FLOAT, "Speed" ),
	DEFINE_INPUTFUNC( FIELD_VOID, "Activate", InputActivate ),
	DEFINE_INPUTFUNC( FIELD_VOID, "Deactivate", InputDeactivate ),
	DEFINE_INPUTFUNC( FIELD_VOID, "ReverseDirection", InputReverseDirection ),
	DEFINE_INPUTFUNC( FIELD_VOID, "Toggle", InputToggle ),
	DEFINE_PHYSPTR( m_pController ),
	DEFINE_FUNCTION( Think ),
END_DATADESC()

void CFuncConveyor::InputReverseDirection( inputdata_t &inputdata )
{
	m_angDirection.x *= -1.0f;
	m_angDirection.y *= -1.0f;
	m_angDirection.z *= -1.0f;
}

bool CFuncConveyor::CreateVPhysics( void )
{
	return VPhysicsInitShadow( false, false ) != NULL;
}

void CFuncConveyor::EndTouch( CBaseEntity *pOther )
{
	IPhysicsObject *pPhysics = pOther->VPhysicsGetObject();
	if ( pPhysics )
	{
		m_pController->DetachObject( pPhysics );
	}

	BaseClass::EndTouch( pOther );
}

void CFuncConveyor::Spawn( void )
{
	SetSolid( SOLID_VPHYSICS );
	SetModel( STRING( GetModelName() ) );
	SetMoveType( MOVETYPE_PUSH );
	AddFlag( FL_WORLDBRUSH | FL_CONVEYOR );

	CreateVPhysics();

	m_pController = physenv->CreateMotionController( this );
	if ( !m_pController )
	{
		RemoveDeferred();
		return;
	}

	m_pController->SetPriority( IPhysicsMotionController::HIGH_PRIORITY );

	IPhysicsObject *pPhysics = VPhysicsGetObject();
	if ( pPhysics )
	{
		pPhysics->SetMaterialIndex( physprops->GetSurfaceIndex( HasSpawnFlags( SF_CONVEYOR_ACTIVE ) ? "conveyor_on" : "conveyor_off" ) );
	}
}

void CFuncConveyor::StartTouch( CBaseEntity *pOther )
{
	if ( !pOther )
		return;

	if ( !pOther->IsPlayer() )
	{
		IPhysicsObject *pPhysics = pOther->VPhysicsGetObject();
		if ( pPhysics )
		{
			pOther->SetGroundEntity( this );
			m_pController->AttachObject( pPhysics, true );
		}
	}

	BaseClass::StartTouch( pOther );
}

void CFuncConveyor::GetGroundVelocityToApply( Vector &vecGroundVel )
{
	if ( HasSpawnFlags( SF_CONVEYOR_ACTIVE ) )
	{
		AngleVectors( m_angDirection, &vecGroundVel );
		vecGroundVel *= m_flSpeed;
	}
	else
	{
		vecGroundVel.Init();
	}
}

IMotionEvent::simresult_e CFuncConveyor::Simulate( IPhysicsMotionController *pController, IPhysicsObject *pObject, float deltaTime, Vector &linear, AngularImpulse &angular )
{
	if ( HasSpawnFlags( SF_CONVEYOR_ACTIVE ) )
	{
		linear.Init();
		angular.Init();

		Vector vecTarget;
		GetGroundVelocityToApply( vecTarget );

		Vector vecVelocity;
		AngularImpulse angVelocity;
		pObject->GetVelocity( &vecVelocity, &angVelocity );

		Vector vecDelta;
		vecDelta.z = 0.0f;

		for ( int i = 0; i < 3; i++ )
		{
			if ( fabs( vecVelocity[i] ) < fabs( vecTarget[i] ) )
				vecDelta[i] = vecTarget[i] - vecVelocity[i];
			else if ( i < 2 )
				vecDelta[i] = -vecVelocity[i] * 0.1f;
		}

		angular = -angVelocity * ( 1.0f / deltaTime );

		pObject->ApplyForceCenter( vecDelta * pObject->GetMass() );

		return SIM_GLOBAL_ACCELERATION;
	}

	return SIM_NOTHING;
}

void CFuncConveyor::InputToggle( inputdata_t &inputdata )
{
	if ( HasSpawnFlags( SF_CONVEYOR_ACTIVE ) )
	{
		RemoveSpawnFlags( SF_CONVEYOR_ACTIVE );
	}
	else
	{
		AddSpawnFlags( SF_CONVEYOR_ACTIVE );
	}
}

void CFuncConveyor::InputDeactivate( inputdata_t &inputdata )
{
	IPhysicsObject *pPhysics = VPhysicsGetObject();
	if ( pPhysics )
	{
		pPhysics->SetMaterialIndex( physprops->GetSurfaceIndex( "conveyor_off" ) );
	}

	RemoveSpawnFlags( SF_CONVEYOR_ACTIVE );
}

void CFuncConveyor::InputActivate( inputdata_t &inputdata )
{
	IPhysicsObject *pPhysics = VPhysicsGetObject();
	if ( pPhysics )
	{
		pPhysics->SetMaterialIndex( physprops->GetSurfaceIndex( "conveyor_on" ) );
	}

	AddSpawnFlags( SF_CONVEYOR_ACTIVE );
}
