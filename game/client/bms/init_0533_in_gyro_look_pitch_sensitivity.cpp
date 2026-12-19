//========= Copyright Crowbar Collective, All rights reserved. ============//
//
// Purpose: Black Mesa's Steam Input support in CInput (joystick and gyro look).
//
//=============================================================================//

#include "cbase.h"
#include "input.h"
#include "inputsystem/iinputsystem.h"
#include "iviewrender.h"
#include "view.h"
#include "iloadingdisc.h"
#include "ienginevgui.h"
#include "cam_thirdperson.h"
#include "bms_weapon_base.h"
#include "bms_shareddefs.h"
#include "c_bms_player.h"

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

// up / down
#define	PITCH	0
// left / right
#define	YAW		1

extern ConVar cam_idealyaw;
extern ConVar cam_idealpitch;
extern ConVar thirdperson_platformer;

extern ConVar cl_forwardspeed;
extern ConVar cl_backspeed;
extern ConVar cl_sidespeed;
extern ConVar cl_yawspeed;
extern ConVar cl_pitchspeed;

extern ConVar sensitivity_IronSightMultiplier;

ConVar in_joy_look_yaw_sensitivity( "in_joy_look_yaw_sensitivity", "0.80", FCVAR_ARCHIVE, "Joystick look yaw sensitivity." );
ConVar in_joy_look_pitch_sensitivity( "in_joy_look_pitch_sensitivity", "0.80", FCVAR_ARCHIVE, "Joystick look pitch sensitivity." );
ConVar in_gyro_look_yaw_sensitivity( "in_gyro_look_yaw_sensitivity", "0.85", FCVAR_ARCHIVE, "Gyro look yaw sensitivity." );
ConVar in_gyro_look_pitch_sensitivity( "in_gyro_look_pitch_sensitivity", "0.85", FCVAR_ARCHIVE, "Gyro look pitch sensitivity." );

struct ControllerDigitalActionToCommand
{
	const char *action;
	const char *cmd;
	int handle;
};

// Map action names to commands; the handles are filled in by InitializeSteamControllerGameActionSets.
static ControllerDigitalActionToCommand g_ControllerDigitalGameActions[] =
{
	{ "attack", "+attack", -1 },
	{ "attack2", "+attack2", -1 },
	{ "duck", "+duck", -1 },
	{ "jump", "+jump", -1 },
	{ "reload", "+reload", -1 },
	{ "sprint", "+speed", -1 },
	{ "use", "+use", -1 },
	{ "zoom", "+zoom", -1 },
	{ "quicktripmine", "+quicktripmine", -1 },
	{ "quickfrag", "+quickfrag", -1 },
	{ "flashlight", "impulse 100", -1 },
	{ "invprev", "invprev", -1 },
	{ "invnext", "invnext", -1 },
	{ "menu", "gameui_activate", -1 },
	{ "quicksave", "save quick", -1 },
	{ "quickload", "load quick", -1 },
	{ "gordon", "use weapon_crowbar", -1 },
	{ "spec_next", "spec_next", -1 },
	{ "spec_prev", "spec_prev", -1 },
	{ "spec_mode", "spec_mode", -1 },
	{ "chooseteam", "chooseteam", -1 },
	{ "showscores", "+showscores", -1 },
};

struct ControllerDigitalActionState
{
	bool bState;
	int nUnknown;
};

static ControllerDigitalActionState g_ControllerDigitalActionState[ARRAYSIZE( g_ControllerDigitalGameActions )];

static int g_ControllerMoveHandle = -1;
static int g_ControllerCameraHandle = -1;
static int g_ControllerJoystickCameraHandle = -1;

static bool s_bUsingController;
static double s_flDisconnectTime = -1.0;

static const char *const s_pszMoveCommands[] = { "+forward", "+back", "+moveleft", "+moveright" };
static const char *const s_pszLookCommands[] = { "+lookup", "+lookdown", "+left", "+right" };

// Multiplayer has no saves: the quicksave action shows the scoreboard there.
inline const char *GetDigitalActionCommand( const ControllerDigitalActionToCommand &cmdmap )
{
	if ( gpGlobals->maxClients > 1 && !V_strcmp( cmdmap.action, "quicksave" ) )
		return "+showscores";
	return cmdmap.cmd;
}

// The data of the controller with the largest active deflection.
static bool GetAnalogActionData( int nAction, InputAnalogActionData_t &data )
{
	V_memset( &data, 0, sizeof( data ) );

	bool bGotData = false;
	float flBestLengthSqr = -1.0f;
	int nControllers = inputsystem->GetNumSteamControllersConnected();
	for ( int i = 0; i < nControllers; ++i )
	{
		InputAnalogActionData_t controllerData;
		if ( !inputsystem->GetAnalogActionData( i, nAction, &controllerData ) )
			continue;

		bGotData = true;
		float flLengthSqr = controllerData.bActive ? controllerData.x * controllerData.x + controllerData.y * controllerData.y : -1.0f;
		if ( flLengthSqr > flBestLengthSqr )
		{
			flBestLengthSqr = flLengthSqr;
			data = controllerData;
		}
	}

	return bGotData;
}

// The sum of every active controller's data.
static bool GetSummedAnalogActionData( int nAction, InputAnalogActionData_t &data )
{
	V_memset( &data, 0, sizeof( data ) );

	bool bGotData = false;
	int nControllers = inputsystem->GetNumSteamControllersConnected();
	for ( int i = 0; i < nControllers; ++i )
	{
		InputAnalogActionData_t controllerData;
		if ( !inputsystem->GetAnalogActionData( i, nAction, &controllerData ) )
			continue;

		bGotData = true;
		if ( controllerData.bActive )
		{
			if ( !data.bActive )
			{
				data.eMode = controllerData.eMode;
			}
			data.bActive = true;
			data.x += controllerData.x;
			data.y += controllerData.y;
		}
	}

	return bGotData;
}

// The action is pressed if it is pressed on any controller.
static bool GetCombinedDigitalActionData( int nAction, InputDigitalActionData_t &data )
{
	V_memset( &data, 0, sizeof( data ) );

	bool bGotData = false;
	int nControllers = inputsystem->GetNumSteamControllersConnected();
	for ( int i = 0; i < nControllers; ++i )
	{
		InputDigitalActionData_t controllerData;
		if ( !inputsystem->GetDigitalActionData( i, nAction, &controllerData ) )
			continue;

		bGotData = true;
		if ( controllerData.bActive )
		{
			data.bActive = true;
			data.bState = data.bState || controllerData.bState;
		}
	}

	return bGotData;
}

const char *SteamInput_GetDigitalActionForCommand( const char *pszCommand )
{
	for ( int i = 0; i < ARRAYSIZE( g_ControllerDigitalGameActions ); ++i )
	{
		ControllerDigitalActionToCommand &cmdmap = g_ControllerDigitalGameActions[i];
		if ( !V_strcmp( GetDigitalActionCommand( cmdmap ), pszCommand ) )
			return cmdmap.action;
	}

	return NULL;
}

const char *SteamInput_GetAnalogActionForCommand( const char *pszCommand )
{
	for ( int i = 0; i < ARRAYSIZE( s_pszMoveCommands ); ++i )
	{
		if ( !V_stricmp( pszCommand, s_pszMoveCommands[i] ) )
			return "Move";
	}

	for ( int i = 0; i < ARRAYSIZE( s_pszLookCommands ); ++i )
	{
		if ( !V_stricmp( pszCommand, s_pszLookCommands[i] ) )
			return "JoystickCamera";
	}

	return NULL;
}

void CInput::SteamControllerJoystickLook( float frametime, QAngle &viewangles, CUserCmd *cmd )
{
	static ConVarRef cl_pitchdown( "cl_pitchdown" );
	static ConVarRef cl_pitchup( "cl_pitchup" );

	InputAnalogActionData_t lookData;
	if ( !GetAnalogActionData( g_ControllerJoystickCameraHandle, lookData ) )
	{
		DWarning( "InputSystem", 2, "[STEAM INPUT]: Could not get Camera analog action data.\n" );
		return;
	}

	// Clamp input to a vector no longer than 1 unit.
	Vector2D lookDir( lookData.x, lookData.y );
	if ( lookDir.LengthSqr() > 1.0 )
	{
		lookDir.NormalizeInPlace();
	}

	if ( m_bInputDebug )
	{
		engine->Con_NPrintf( m_nInputDebugLine++, "Joystick input: %f, %f", lookDir.x, lookDir.y );
	}

	lookDir *= Vector2D( cl_yawspeed.GetFloat(), cl_pitchspeed.GetFloat() );
	lookDir *= Vector2D( in_joy_look_yaw_sensitivity.GetFloat(), in_joy_look_pitch_sensitivity.GetFloat() );

	C_BlackMesaPlayer *pPlayer = ToBlackMesaPlayer( C_BasePlayer::GetLocalPlayer() );
	if ( pPlayer )
	{
		C_BlackMesaBaseWeapon *pWeapon = pPlayer->GetActiveBlackMesaWeapon();
		if ( pWeapon && pWeapon->InIronsights() && pWeapon->GetWeaponID() == WEAPON_CROSSBOW )
		{
			lookDir *= sensitivity_IronSightMultiplier.GetFloat() * 0.78f;
		}
	}

	float yaw = CAM_CapYaw( lookDir.x );
	float pitch = CAM_CapPitch( lookDir.y );
	yaw *= frametime;
	pitch *= frametime;

	if ( m_bInputDebug )
	{
		engine->Con_NPrintf( m_nInputDebugLine++, "Joystick Yaw: %f", yaw );
		engine->Con_NPrintf( m_nInputDebugLine++, "Joystick Pitch: %f", pitch );
	}

	if ( CAM_IsThirdPerson() )
	{
		if ( yaw )
		{
			Vector vecCameraOffset = g_ThirdPersonManager.GetCameraOffsetAngles();

			// use the stick to orbit the camera around the player, and update the idealAngle
			vecCameraOffset[YAW] -= yaw;
			cam_idealyaw.SetValue( vecCameraOffset[ YAW ] - viewangles[ YAW ] );
			viewangles[YAW] -= yaw;
		}
	}
	else
	{
		// Otherwize, use the stick to spin around vertical axis
		viewangles[YAW] -= yaw;
	}

	if ( CAM_IsThirdPerson() && thirdperson_platformer.GetInt() )
	{
		if ( pitch )
		{
			// use the stick to orbit the camera around the player, and update the idealAngle
			Vector vecCameraOffset = g_ThirdPersonManager.GetCameraOffsetAngles();
			vecCameraOffset[PITCH] += pitch;
			cam_idealpitch.SetValue( vecCameraOffset[ PITCH ] - viewangles[ PITCH ] );
		}
	}
	else
	{
		viewangles[PITCH] -= pitch;

		// Check pitch bounds
		viewangles[PITCH] = clamp ( viewangles[PITCH], -cl_pitchdown.GetFloat(), cl_pitchup.GetFloat() );
	}
}

void CInput::SteamControllerGyroLook( float frametime, QAngle &viewangles, CUserCmd *cmd )
{
	static ConVarRef cl_pitchdown( "cl_pitchdown" );
	static ConVarRef cl_pitchup( "cl_pitchup" );

	if ( CAM_IsThirdPerson() )
		return;

	InputAnalogActionData_t gyroData;
	if ( !GetSummedAnalogActionData( g_ControllerCameraHandle, gyroData ) )
	{
		DWarning( "InputSystem", 2, "[STEAM INPUT]: Could not get Camera analog action data.\n" );
		return;
	}

	if ( gyroData.bActive )
	{
		if ( m_bInputDebug )
		{
			engine->Con_NPrintf( m_nInputDebugLine++, "Gyro input: %f, %f", gyroData.x, gyroData.y );
		}

		float yaw = gyroData.x * in_gyro_look_yaw_sensitivity.GetFloat() * TICK_INTERVAL;
		float pitch = in_gyro_look_pitch_sensitivity.GetFloat() * gyroData.y * TICK_INTERVAL;

		viewangles[YAW] -= yaw;
		viewangles[PITCH] += pitch;

		if ( m_bInputDebug )
		{
			engine->Con_NPrintf( m_nInputDebugLine++, "Gyro computed delta: %f, %f", yaw, pitch );
		}
	}

	if ( viewangles[PITCH] > cl_pitchdown.GetFloat() )
	{
		viewangles[PITCH] = cl_pitchdown.GetFloat();
	}
	if ( viewangles[PITCH] < -cl_pitchup.GetFloat() )
	{
		viewangles[PITCH] = -cl_pitchup.GetFloat();
	}

	cmd->mousedx = (int)gyroData.x;
	cmd->mousedy = (int)gyroData.y;
}

bool CInput::InitializeSteamControllerGameActionSets()
{
	if ( !inputsystem->IsSteamInputAvailable() )
		return false;

	V_memset( g_ControllerDigitalActionState, 0, sizeof( g_ControllerDigitalActionState ) );

	bool bGotHandle = true;
	for ( int i = 0; i < ARRAYSIZE( g_ControllerDigitalGameActions ); ++i )
	{
		int handle = inputsystem->RegisterDigitalAction( g_ControllerDigitalGameActions[i].action );
		if ( handle == -1 )
			bGotHandle = false;
		else
			g_ControllerDigitalGameActions[i].handle = handle;
	}

	g_ControllerMoveHandle = inputsystem->RegisterAnalogAction( "Move" );
	if ( g_ControllerMoveHandle == -1 )
		bGotHandle = false;

	g_ControllerCameraHandle = inputsystem->RegisterAnalogAction( "Camera" );
	if ( g_ControllerCameraHandle == -1 )
		bGotHandle = false;

	g_ControllerJoystickCameraHandle = inputsystem->RegisterAnalogAction( "JoystickCamera" );
	if ( g_ControllerJoystickCameraHandle == -1 )
		bGotHandle = false;

	if ( bGotHandle )
		m_PreferredGameActionSet = GAME_ACTION_SET_MENUCONTROLS;

	return bGotHandle;
}

//-----------------------------------------------------------------------------
// Purpose: SteamControllerMove -- main entry point for applying Steam Controller Movements
// Input  : *cmd - 
//-----------------------------------------------------------------------------
void CInput::SteamControllerMove( float frametime, CUserCmd *cmd )
{
	if ( m_bInputDebug )
	{
		m_nInputDebugLine = 15;
		engine->Con_NPrintf( m_nInputDebugLine++, "Client Input" );
		engine->Con_NPrintf( m_nInputDebugLine++, "---------------------------------" );
	}

	// Steam Input can briefly report zero devices during a reconnect. Only
	// pause a live single-player game that was using the last controller.
	if ( inputsystem->GetNumSteamControllersConnected() > 0 )
	{
		s_bUsingController = inputsystem->GetLastInputSource() == INPUT_SOURCE_CONTROLLER;
		s_flDisconnectTime = -1.0;
	}
	else if ( s_bUsingController )
	{
		if ( !engine->IsInGame() || gpGlobals->maxClients > 1 || engine->IsPaused() ||
			engine->IsDrawingLoadingImage() || engine->IsLevelMainMenuBackground() || enginevgui->IsGameUIVisible() )
		{
			s_bUsingController = false;
		}
		else if ( s_flDisconnectTime < 0.0 )
		{
			s_flDisconnectTime = Plat_FloatTime();
		}
		else if ( Plat_FloatTime() - s_flDisconnectTime >= 0.5 )
		{
			s_bUsingController = false;
			engine->ClientCmd_Unrestricted( "pause" );
			if ( loadingdisc )
				loadingdisc->SetPausedVisible( true, -1.0f );
		}
	}

	if ( !inputsystem->IsSteamInputActive() )
		return;
	if ( !inputsystem->IsSteamControllerActive() )
		return;

	// Initialize action handles if we haven't successfully done so already.
	if ( !m_bSteamControllerGameActionsInitialized )
	{
		m_bSteamControllerGameActionsInitialized = InitializeSteamControllerGameActionSets();
		if ( !m_bSteamControllerGameActionsInitialized )
			return;
#ifndef _MSC_VER
		inputsystem->ActivateSteamControllerActionSet( m_PreferredGameActionSet );
	}
	else
	{
		inputsystem->ActivateSteamControllerActionSet( m_PreferredGameActionSet );
#endif
	}

#ifdef _MSC_VER
	inputsystem->ActivateSteamControllerActionSet( m_PreferredGameActionSet );
#endif

	QAngle	viewangles;
	engine->GetViewAngles( viewangles );

	view->StopPitchDrift();

	for ( int i = 0; i < ARRAYSIZE( g_ControllerDigitalGameActions ); ++i )
	{
		ControllerDigitalActionToCommand &cmdmap = g_ControllerDigitalGameActions[ i ];
		ControllerDigitalActionState &state = g_ControllerDigitalActionState[ i ];

		InputDigitalActionData_t data;
		if ( !GetCombinedDigitalActionData( cmdmap.handle, data ) )
		{
			DWarning( "InputSystem", 2, "[STEAM INPUT]: Could not get data for action %s.\n", cmdmap.action );
			continue;
		}

		if ( data.bActive && data.bState != state.bState )
		{
			const char *pszCmd = GetDigitalActionCommand( cmdmap );
			if ( data.bState || pszCmd[0] == '+' )
			{
				char cmdbuf[128];
				Q_snprintf( cmdbuf, sizeof( cmdbuf ), "%s", pszCmd );
				if ( !data.bState )
				{
					cmdbuf[0] = '-';
				}

				engine->ClientCmd_Unrestricted( cmdbuf );
			}

			state.bState = data.bState;
		}
	}

	InputAnalogActionData_t moveData;
	if ( GetAnalogActionData( g_ControllerMoveHandle, moveData ) )
	{
		// Clamp input to a vector no longer than 1 unit.
		Vector2D moveDir( moveData.x, moveData.y );
		if ( moveDir.LengthSqr() > 1.0 )
		{
			moveDir.NormalizeInPlace();
		}

		if ( m_bInputDebug )
		{
			engine->Con_NPrintf( m_nInputDebugLine++, "Move Data: %f, %f", moveData.x, moveData.y );
			engine->Con_NPrintf( m_nInputDebugLine++, "Move Direction: %f, %f", moveDir.x, moveDir.y );
		}

		// Apply forward/back movement
		if ( moveDir.y > 0.0 )
		{
			cmd->forwardmove += cl_forwardspeed.GetFloat() * moveDir.y;
		}
		else
		{
			cmd->forwardmove += cl_backspeed.GetFloat() * moveDir.y;
		}

		// Apply sidestep movement
		cmd->sidemove += cl_sidespeed.GetFloat() * moveDir.x;
	}
	else
	{
		DWarning( "InputSystem", 2, "[STEAM INPUT]: Could not get Move analog action data.\n" );
	}

	// CreateMove and ExtraMouseSample can both run for the same frame.
	// Integrate stick velocity over that frame once, and use each gyro
	// displacement only once even when several simulation ticks run.
	float sampleTime = MIN( frametime, m_flRemainingJoystickSampleTime );
	if ( sampleTime > 0.0f )
	{
		m_flRemainingJoystickSampleTime -= sampleTime;
		SteamControllerJoystickLook( sampleTime, viewangles, cmd );
	}
	static int lastGyroPoll = -1;
	const int poll = inputsystem->GetPollCount();
	if ( poll != lastGyroPoll )
	{
		lastGyroPoll = poll;
		SteamControllerGyroLook( frametime, viewangles, cmd );
	}

	engine->SetViewAngles( viewangles );
}

void CInput::SetPreferredGameActionSet( GameActionSet_t action_set )
{
	if ( m_PreferredGameActionSet != action_set )
	{
		m_PreferredGameActionSet = action_set;
		inputsystem->ActivateSteamControllerActionSet( m_PreferredGameActionSet );
	}
}

GameActionSet_t CInput::GetPreferredGameActionSet()
{
	return m_PreferredGameActionSet;
}

void CInput::SetGameActionSetFlags( GameActionSetFlags_t action_set_flags )
{
	m_GameActionSetFlags = action_set_flags;
}

bool CInput::IsSteamControllerActive()
{
	return m_bSteamControllerGameActionsInitialized && inputsystem->IsSteamControllerActive();
}
