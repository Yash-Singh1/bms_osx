//========= Copyright Valve Corporation, All rights reserved. ============//
//
// Purpose: An application framework  
//
//=============================================================================//

#include "SDL.h"
#include "SDL_opengl.h"
#ifdef OSX
#include <OpenGL/OpenGL.h>
#include <stdlib.h>

bool MacSDLWindowIsVisible( SDL_Window *pWindow, bool bFullscreen );
int MacSDLWindowTitleBarHeight( SDL_Window *pWindow );
#endif

#include "appframework/ilaunchermgr.h"
#include "inputsystem/ButtonCode.h"

#include "togl/rendermechanism.h"

#include "tier0/vprof_telemetry.h"
#include "tier0/icommandline.h"

#include "tier1/utllinkedlist.h"
#include "tier1/convar.h"

// NOTE: This has to be the last file included! (turned off below, since this is included like a header)
#include "tier0/memdbgon.h"

#ifdef GLMPRINTF
#undef GLMPRINTF
#endif

#if GLMDEBUG
#define GLMPRINTF(args)	printf args
#else
#define GLMPRINTF(args)
#endif





ConVar gl_blit_halfx( "gl_blit_halfx", "0" );
ConVar gl_blit_halfy( "gl_blit_halfy", "0" );
ConVar gl_swapdebug( "gl_swapdebug", "0");
ConVar gl_swaplimit( "gl_swaplimit", "0");
ConVar gl_swapinterval( "gl_swapinterval", "0");
ConVar gl_swaplimit_mt( "gl_swaplimit_mt", "3");
ConVar gl_disable_forced_vsync( "gl_disable_forced_vsync", "0" );
ConVar gl_swaptear( "gl_swaptear", "1" );
ConVar gl_finish( "gl_finish", "0" );

ConVar sdl_double_click_size( "sdl_double_click_size", "2" );
ConVar sdl_double_click_time( "sdl_double_click_time", "400" );

#if defined( DX_TO_GL_ABSTRACTION )
COpenGLEntryPoints *gGL = NULL;
#endif

const int kBogusSwapInterval = INT_MAX;

/*
From Ryan Gordon:
 
SDL's FULLSCREEN_DESKTOP mode on the mac now
puts the game in its own fullscreen Space on OS X 10.7 and later, as of
SDL 2.0.3, I think.

There were several benefits to this, but it's possible (likely even)
that Apple unhelpfully clamps you to vsync in this scenario, which would
explain the 60fps max.

There are a few options:
- SDL_WINDOW_FULLSCREEN mode will not use this new magic (only
SDL_WINDOW_FULLSCREEN_DESKTOP), but that brings other problems and I
wouldn't recommend a drastic change like that.

- You can force the old behavior with this hint:

     SDL_SetHint(SDL_HINT_VIDEO_MAC_FULLSCREEN_SPACES, "1");

...which must be called before SDL_Init(SDL_INIT_VIDEO) at the moment
(that can be changed if you'd like to add a menu option that wants to
toggle this setting at runtime, though). One can also force this with an
environment variable, for what that's worth to most Mac users:

     export SDL_VIDEO_MAC_FULLSCREEN_SPACES=0

- I haven't tried it, but maybe one can force vsync off with
SDL_GL_SetSwapInterval(), and it's just that the default is different
for Fullscreen Spaces? Simplest solution if it works, but I don't know.

You can certainly just force it off to put the game back to the way it
worked before, but the user experience is much nicer when you can just
slide between the game and your desktop, etc. Discounting the clamp to
Vsync, we found that a Fullscreen Space got a slightly faster framerate,
too (plus it's how Apple "wants" you to do fullscreen at this point, etc).

And of course, this is Mac-specific: this is in the Cocoa backend, and
thus doesn't affect Windows or Linux, etc. 
*/

static void DebugPrintf( const char *pMsg, ... )
{
	va_list args;
	va_start( args, pMsg );
	char buf[2048];
	V_vsnprintf( buf, sizeof( buf ), pMsg, args );
	va_end( args );

	Plat_DebugString( buf );
}

// #define SDLAPP_DEBUG
#ifdef SDLAPP_DEBUG
class LinuxAppFuncLogger
{
	public:
		LinuxAppFuncLogger( const char *funcName ) : m_funcName( funcName )
		{
			printf( ">%s\n", m_funcName );
		};
		
		LinuxAppFuncLogger( const char *funcName, char *fmt, ... )
		{
			m_funcName = funcName;

			va_list	vargs;
			va_start(vargs, fmt);
			vprintf( fmt, vargs );
			va_end( vargs );
		}
		
		~LinuxAppFuncLogger( )
		{
			printf( "<%s\n", m_funcName );
		};
	
		const char *m_funcName;
};
#define	SDLAPP_FUNC			LinuxAppFuncLogger _logger_( __FUNCTION__ )
#else
#define SDLAPP_FUNC
#endif


#if defined( DX_TO_GL_ABSTRACTION )
void	CheckGLError( int line )
{
	SDLAPP_FUNC;

	// Don't check this in enabled! glGetError() is extremely slow with threaded drivers.
	return;
	//char errbuf[1024];

	//borrowed from GLMCheckError.. slightly different
	
	
	GLenum errorcode = (GLenum)gGL->glGetError();
	//GLenum errorcode2 = 0;
	if ( errorcode != GL_NO_ERROR )
	{
		const char	*decodedStr = GLMDecode( eGL_ERROR, errorcode );

		printf( "\n(%d) GL Error %08x = '%s'", line, errorcode, decodedStr );
	}
}
#endif

//-----------------------------------------------------------------------------
#if !defined( DEDICATED )

void *VoidFnPtrLookup_GlMgr(const char *fn, bool &okay, const bool bRequired, void *fallback)
{
	void *retval = NULL;
	if ((!okay) && (!bRequired))  // always look up if required (so we get a complete list of crucial missing symbols).
		return NULL;

	// The SDL path would work on all these platforms, if we were using SDL there, too...
#if defined( USE_SDL )
	// SDL does the right thing, so we never need to use tier0 in this case.
	retval = SDL_GL_GetProcAddress(fn);
	//printf("CDynamicFunctionOpenGL: SDL_GL_GetProcAddress(\"%s\") returned %p\n", fn, retval);
	if ((retval == NULL) && (fallback != NULL))
	{
		//printf("CDynamicFunctionOpenGL: Using fallback %p for \"%s\"\n", fallback, fn);
		retval = fallback;
	}
#else
	#error Unimplemented
#endif

	// Note that a non-NULL response doesn't mean it's safe to call the function!
	//  You always have to check that the extension is supported;
	//  an implementation MAY return NULL in this case, but it doesn't have to (and doesn't, with the DRI drivers).
	okay = (okay && (retval != NULL));
	if (bRequired && !okay)
	{
		// We can't continue execution, because one or more GL function pointers will be NULL.
		Error( "Could not find required OpenGL entry point '%s'! Either your video card is unsupported, or your OpenGL driver needs to be updated.\n", fn);
	}
	
	return retval;
}

class CSDLMgr : public ILauncherMgr
{
public:

	CSDLMgr();

// ILauncherMgr impls.
public:
	virtual bool Connect( CreateInterfaceFn factory );
	virtual void Disconnect();
	
	virtual void *QueryInterface( const char *pInterfaceName );
	
	// Init, shutdown
	virtual InitReturnVal_t Init();
	virtual void Shutdown();

#ifndef _LINUX
	virtual const AppSystemInfo_t* GetDependencies() { return NULL; }
	virtual AppSystemTier_t GetTier() { return APP_SYSTEM_TIER_OTHER; }
	virtual void Reconnect( CreateInterfaceFn factory, const char *pInterfaceName ) { ReconnectInterface( factory, pInterfaceName ); }
#endif

	virtual bool CreateGameWindow( const char *pTitle, bool bWindowed, int width, int height );
	
	virtual void IncWindowRefCount();
	virtual void DecWindowRefCount();
				
	// Get the next N events. The function returns the number of events that were filled into your array.
	virtual int GetEvents( CCocoaEvent *pEvents, int nMaxEventsToReturn, bool debugEvents = false );
#ifdef LINUX
	virtual int PeekAndRemoveKeyboardEvents( bool *pbEsc, bool *pbReturn, bool *pbSpace, bool debugEvent = false );
#endif

	// Set the mouse cursor position.
	virtual void SetCursorPosition( int x, int y );
	
	virtual void *GetWindowRef() { return (void *)m_Window; }

	virtual void SetWindowFullScreen( bool bFullScreen, int nWidth, int nHeight );
	virtual bool IsWindowFullScreen() { return m_bFullScreen; }
	virtual void MoveWindow( int x, int y );
	virtual void SizeWindow( int width, int tall );
	virtual void PumpWindowsMessageLoop();
#ifdef OSX
	void MapWindowPoint( int x, int y, int &nRenderX, int &nRenderY );
#endif
		
	virtual void DestroyGameWindow();
	virtual void SetApplicationIcon( const char *pchAppIconFile );
	
	virtual void GetMouseDelta( int &x, int &y, bool bIgnoreNextMouseDelta = false );

	virtual void GetNativeDisplayInfo( int nDisplay, uint &nWidth, uint &nHeight, uint &nRefreshHz ); // Retrieve the size of the monitor (desktop)
	virtual void RenderedSize( uint &width, uint &height, bool set );	// either set or retrieve rendered size value (from dxabstract)
	virtual void DisplayedSize( uint &width, uint &height );			// query backbuffer size (window size whether FS or windowed)

#if defined( DX_TO_GL_ABSTRACTION )
	virtual void GetDesiredPixelFormatAttribsAndRendererInfo( uint **ptrOut, uint *countOut, GLMRendererInfoFields *rendInfoOut );

	virtual PseudoGLContextPtr	GetMainContext();
	// Get the NSGLContext for a window's main view - note this is the carbon windowref as an argument
	virtual PseudoGLContextPtr GetGLContextForWindow( void* windowref ) { return (PseudoGLContextPtr)m_GLContext; }
	virtual PseudoGLContextPtr CreateExtraContext();
	virtual void DeleteContext( PseudoGLContextPtr hContext );
	virtual bool MakeContextCurrent( PseudoGLContextPtr hContext );
	virtual GLMDisplayDB *GetDisplayDB( void );

	virtual void ShowPixels( CShowPixelsParams *params );
#endif

	virtual void GetStackCrawl( CStackCrawlParams *params );

	virtual void WaitUntilUserInput( int msSleepTime );

	// Post an event to the input event queue.
	// if debugEvent is true, post it to the debug event queue.
	void PostEvent( const CCocoaEvent &theEvent, bool debugEvent=false );

	// ask if an event is debug flavor or not.
	bool IsDebugEvent( CCocoaEvent& event );

	virtual void SetMouseVisible( bool bState );
	virtual void SetMouseCursor( SDL_Cursor *hCursor );
	virtual void SetForbidMouseGrab( bool bForbidMouseGrab ) { m_bForbidMouseGrab = bForbidMouseGrab; }

	virtual void OnFrameRendered();

	virtual void SetGammaRamp( const uint16 *pRed, const uint16 *pGreen, const uint16 *pBlue );
			
	virtual double GetPrevGLSwapWindowTime() { return m_flPrevGLSwapWindowTime; }

	// Called to create a game window that will be hidden, designed for
	// getting an OpenGL context going so we can begin initializing things.
	bool CreateHiddenGameWindow( const char *pTitle, int width, int height );
					
private:
#ifdef OSX
	void UpdateWindowMouseMapping();
	const char *CheckMacWindow( bool bFullscreen );
	void RecoverMacWindow( int nDisplay, const char *pReason );
	void FitMacWindowToDisplay( int nDisplay, bool bFill );
	void SyncMacWindowState();
	int m_nMacDisplayPreference;
#endif
	void handleKeyInput( const SDL_Event &event );

#if defined( DX_TO_GL_ABSTRACTION )
	SDL_GLContext m_GLContext;
	GLuint m_readFBO;
	GLMDisplayDB *m_displayDB;
#endif

#if defined( OSX )
	// bool					m_leopard;					// true if <10.6.3 and we have to do extra work for fullscreen handling
	bool					m_force_vsync;				// true if 10.6.4 + bad NV driver
#endif

	uint m_nWindowRefCount;

	SDL_Window *m_Window;

	bool m_bCursorVisible;
	bool m_bSetMouseVisibleCalled;
	SDL_Cursor *m_hCursor;
	bool m_bSetMouseCursorCalled;

	bool m_bHasFocus;
	bool m_bFullScreen;
	bool m_SizeWindowFullScreenState; // fullscreen state when SizeWindow() was called.
	bool m_bForbidMouseGrab;

	bool m_WindowShownAndRaised;

	int m_nMouseXDelta;
	int m_nMouseYDelta;

	int m_ScreenWidth;
	int m_ScreenHeight;

	int m_renderedWidth;
	int m_rendererHeight;

	int m_WindowWidth;
	int m_WindowHeight;

  	bool m_bExpectSyntheticMouseMotion;
	int m_nMouseTargetX;
	int m_nMouseTargetY;
	int m_nWarpDelta;
	bool m_bRawInput;

	int m_lastKnownSwapInterval;	// -1 if unknown, 0/1 otherwise
	int m_lastKnownSwapLimit;		// -1 if unknown, 0/1 otherwise

	int m_pixelFormatAttribs[32];
	int m_pixelFormatAttribCount;

	float m_flMouseXScale;
	float m_flMouseYScale;

	// !!! FIXME: can we rename these from "Cocoa"?
	CThreadMutex m_CocoaEventsMutex;					// use for either queue below
	CUtlLinkedList<CCocoaEvent,int> m_CocoaEvents;
	CUtlLinkedList<CCocoaEvent,int> m_DebugEvents;		// intercepted keys which wil be passed over to GLM

	uint m_keyModifierMask;
	uint32_t m_keyModifiers;
	uint32_t m_mouseButtons;

	bool m_bGotMouseButtonDown;
	Uint32 m_MouseButtonDownTimeStamp;
	int m_MouseButtonDownX;
	int m_MouseButtonDownY;
			
	double m_flPrevGLSwapWindowTime;
};

ILauncherMgr *g_pLauncherMgr = NULL;

void* CreateSDLMgr()
{
	if ( g_pLauncherMgr == NULL )
	{
		g_pLauncherMgr = new CSDLMgr();
	}
	return (void *)g_pLauncherMgr;
}

// Display index where we are currently fullscreen on (or -1).
ConVar sdl_displayindex_fullscreen( "sdl_displayindex_fullscreen", "-1", FCVAR_HIDDEN );

// Display index to show window on.
#ifndef OSX
static bool g_bSDLDisplayindexSet = false;
#endif
static void sdl_displayindex_changed( IConVar *pConVar, const char *pOldString, float flOldValue );
ConVar sdl_displayindex( "sdl_displayindex", "0", FCVAR_HIDDEN, "SDL fullscreen display index.", sdl_displayindex_changed );
static void sdl_displayindex_changed( IConVar *pConVar, const char *pOldString, float flOldValue )
{
	int NumVideoDisplays = SDL_GetNumVideoDisplays();

	if ( ( sdl_displayindex.GetInt() < 0 ) || ( sdl_displayindex.GetInt() >= NumVideoDisplays ) )
	{
		sdl_displayindex.SetValue( 0 );
	}

#ifndef OSX
	g_bSDLDisplayindexSet = true;
#endif
}


#ifndef OSX
// Return display index of largest SDL display ( plus width & height ).
static int GetLargestDisplaySize( int& Width, int& Height )
{
	int nDisplay = 0;

	Width = 640;
	Height = 480;

	for ( int i = 0; i < SDL_GetNumVideoDisplays(); i++ )
	{
		SDL_Rect rect = { 0, 0, 0, 0 };

		SDL_GetDisplayBounds( i, &rect );

		if ( ( rect.w > Width ) || ( ( rect.w == Width ) && ( rect.h > Height ) ) )
		{
			Width = rect.w;
			Height = rect.h;

			nDisplay = i;
		}
	}

	return nDisplay;
}
#endif

#ifdef OSX
static bool IsSDLTestInputEnabled()
{
	return CommandLine()->FindParm( "-testinput" ) != 0;
}

// Distinguish script events from genuine device events without changing SDL's device state.
static const Uint32 kTestInputWindowId = 0xFFFFFFFFu;
static Uint32 s_nTestTextEvent;

#ifdef PLATFORM_64BITS
static SDL_GameController *s_pTestController;

static void DetachSDLTestController()
{
	if ( !s_pTestController )
		return;

	const SDL_JoystickID instance = SDL_JoystickInstanceID( SDL_GameControllerGetJoystick( s_pTestController ) );
	SDL_GameControllerClose( s_pTestController );
	s_pTestController = NULL;

	// Other virtual devices can change indices. Find ours by the stable instance ID.
	for ( int i = 0; i < SDL_NumJoysticks(); ++i )
	{
		if ( SDL_JoystickGetDeviceInstanceID( i ) == instance )
		{
			if ( SDL_JoystickDetachVirtual( i ) < 0 )
				Warning( "testinput_pad: detach failed: %s\n", SDL_GetError() );
			break;
		}
	}
	SDL_QuitSubSystem( SDL_INIT_GAMECONTROLLER );
}

CON_COMMAND( testinput_pad, "Drive a virtual SDL controller. Requires -testinput -nocontrollers." )
{
	if ( !IsSDLTestInputEnabled() || !CommandLine()->FindParm( "-nocontrollers" ) )
	{
		Warning( "testinput_pad requires -testinput -nocontrollers at launch.\n" );
		return;
	}

	const char *kind = args[1];
	if ( !V_strcmp( kind, "attach" ) && !s_pTestController )
	{
		// Disable physical controller backends in both SDL2 and SDL3 (via sdl2-compat).
		SDL_SetHintWithPriority( "SDL_JOYSTICK_HIDAPI", "0", SDL_HINT_OVERRIDE );
		SDL_SetHintWithPriority( "SDL_JOYSTICK_IOKIT", "0", SDL_HINT_OVERRIDE );
		SDL_SetHintWithPriority( "SDL_JOYSTICK_MFI", "0", SDL_HINT_OVERRIDE );
		SDL_SetHintWithPriority( SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1", SDL_HINT_OVERRIDE );
		if ( SDL_InitSubSystem( SDL_INIT_GAMECONTROLLER ) < 0 )
		{
			Warning( "testinput_pad: SDL controller init failed: %s\n", SDL_GetError() );
			return;
		}

		const int index = SDL_JoystickAttachVirtual( SDL_JOYSTICK_TYPE_GAMECONTROLLER,
			SDL_CONTROLLER_AXIS_MAX, SDL_CONTROLLER_BUTTON_MAX, 0 );
		if ( index >= 0 )
			s_pTestController = SDL_GameControllerOpen( index );

		if ( !s_pTestController )
		{
			Warning( "testinput_pad: attach failed: %s\n", SDL_GetError() );
			if ( index >= 0 )
				SDL_JoystickDetachVirtual( index );
			SDL_QuitSubSystem( SDL_INIT_GAMECONTROLLER );
		}
		else
		{
			Msg( "testinput_pad: attached %s\n", SDL_GameControllerName( s_pTestController ) );
		}
		return;
	}

	if ( !V_strcmp( kind, "detach" ) )
	{
		DetachSDLTestController();
		return;
	}

	if ( s_pTestController && args.ArgC() == 4 )
	{
		SDL_Joystick *pJoystick = SDL_GameControllerGetJoystick( s_pTestController );
		const int value = V_atoi( args[3] );
		int result = -1;
		if ( !V_strcmp( kind, "axis" ) )
		{
			const SDL_GameControllerAxis axis = SDL_GameControllerGetAxisFromString( args[2] );
			result = SDL_JoystickSetVirtualAxis( pJoystick, axis, clamp( value, -32768, 32767 ) );
		}
		else if ( !V_strcmp( kind, "button" ) )
		{
			const SDL_GameControllerButton button = SDL_GameControllerGetButtonFromString( args[2] );
			result = SDL_JoystickSetVirtualButton( pJoystick, button, value != 0 );
		}

		if ( result < 0 )
			Warning( "testinput_pad: failed to set virtual controller state: %s\n", SDL_GetError() );
		return;
	}

	Msg( "testinput_pad attach | detach | axis <SDL name> <value> | button <SDL name> <down:0|1>\n" );
}
#endif

CON_COMMAND( testinput, "Queue an SDL event from a cfg. Requires -testinput." )
{
	if ( !IsSDLTestInputEnabled() )
	{
		Warning( "testinput requires -testinput at launch.\n" );
		return;
	}

	SDL_Event event = {};
	const char *kind = args[1];
	if ( !V_strcmp( kind, "key" ) && (args.ArgC() == 5 || args.ArgC() == 6) )
	{
		const int scancode = V_atoi( args[3] );
		if ( scancode <= SDL_SCANCODE_UNKNOWN || scancode >= SDL_NUM_SCANCODES )
		{
			Warning( "testinput: invalid SDL scancode.\n" );
			return;
		}
		const bool down = V_atoi( args[2] ) != 0;
		event.type = down ? SDL_KEYDOWN : SDL_KEYUP;
		event.key.windowID = kTestInputWindowId;
		event.key.state = down ? SDL_PRESSED : SDL_RELEASED;
		event.key.keysym.scancode = static_cast<SDL_Scancode>( scancode );
		event.key.keysym.sym = V_atoi( args[4] );
		event.key.keysym.mod = V_atoi( args[5] );
	}
	else if ( !V_strcmp( kind, "text" ) && args.ArgC() == 3 &&
		strlen( args[2] ) < sizeof( event.text.text ) )
	{
		// sdl2-compat cannot translate a pushed SDL2 text event to SDL3.
		// Carry the text through the same SDL queue in a registered user event.
		if ( !s_nTestTextEvent )
		{
			const Uint32 type = SDL_RegisterEvents( 1 );
			if ( type == static_cast<Uint32>( -1 ) )
			{
				Warning( "testinput: could not register the text event: %s\n", SDL_GetError() );
				return;
			}
			s_nTestTextEvent = type;
		}

		char *pText = new char[SDL_TEXTINPUTEVENT_TEXT_SIZE];
		V_strncpy( pText, args[2], SDL_TEXTINPUTEVENT_TEXT_SIZE );
		event.type = s_nTestTextEvent;
		event.user.windowID = kTestInputWindowId;
		event.user.data1 = pText;
	}
	else if ( !V_strcmp( kind, "motion" ) && args.ArgC() == 6 )
	{
		event.type = SDL_MOUSEMOTION;
		event.motion.windowID = kTestInputWindowId;
		event.motion.x = V_atoi( args[2] );
		event.motion.y = V_atoi( args[3] );
		event.motion.xrel = clamp( V_atoi( args[4] ), -32768, 32767 );
		event.motion.yrel = clamp( V_atoi( args[5] ), -32768, 32767 );
	}
	else if ( !V_strcmp( kind, "button" ) && args.ArgC() == 6 )
	{
		const bool down = V_atoi( args[2] ) != 0;
		event.type = down ? SDL_MOUSEBUTTONDOWN : SDL_MOUSEBUTTONUP;
		event.button.windowID = kTestInputWindowId;
		event.button.state = down ? SDL_PRESSED : SDL_RELEASED;
		event.button.button = clamp( V_atoi( args[3] ), 1, 5 );
		event.button.x = V_atoi( args[4] );
		event.button.y = V_atoi( args[5] );
	}
	else if ( !V_strcmp( kind, "wheel" ) && args.ArgC() == 3 )
	{
		event.type = SDL_MOUSEWHEEL;
		event.wheel.windowID = kTestInputWindowId;
		event.wheel.y = clamp( V_atoi( args[2] ), -32768, 32767 );
#if SDL_VERSION_ATLEAST( 2, 0, 18 )
		event.wheel.preciseY = event.wheel.y;
#endif
	}
	else if ( !V_strcmp( kind, "focus" ) && args.ArgC() == 3 )
	{
		event.type = SDL_WINDOWEVENT;
		event.window.windowID = kTestInputWindowId;
		event.window.event = V_atoi( args[2] ) ? SDL_WINDOWEVENT_FOCUS_GAINED : SDL_WINDOWEVENT_FOCUS_LOST;
	}
	else if ( !V_strcmp( kind, "quit" ) && args.ArgC() == 2 )
	{
		event.type = SDL_QUIT;
	}
	else
	{
		Msg( "testinput key <down:0|1> <scancode> <keycode> [modifiers]\n"
			"testinput text <UTF-8 string under 32 bytes>\n"
			"testinput motion <x> <y> <dx> <dy>\n"
			"testinput button <down:0|1> <button> <x> <y>\n"
			"testinput wheel <y> | focus <gained:0|1> | quit\n" );
		return;
	}

	if ( SDL_PushEvent( &event ) != 1 )
	{
		if ( event.type == s_nTestTextEvent )
			delete[] static_cast<char *>( event.user.data1 );
		Warning( "testinput: SDL did not queue the event: %s\n", SDL_GetError() );
	}
}
#endif

CON_COMMAND( grab_window, "grab/ungrab window." )
{
#ifdef OSX
	if ( IsSDLTestInputEnabled() )
		return;
#endif
	if ( g_pLauncherMgr && g_pLauncherMgr->GetWindowRef() )
	{
		SDL_bool bGrab;
		SDL_Window *pWindow = ( SDL_Window * )g_pLauncherMgr->GetWindowRef();

		if ( args.ArgC() >= 2 )
		{
			bGrab = ( args[ 1 ][ 0 ] == '1' ) ? SDL_TRUE : SDL_FALSE;
		}
		else
		{
			bGrab = SDL_GetWindowGrab( pWindow ) ? SDL_FALSE : SDL_TRUE;
		}

		g_pLauncherMgr->SetForbidMouseGrab( !bGrab );

		if ( bGrab != SDL_GetWindowGrab( pWindow ) )
		{
			Msg( "SetWindowGrab( %s )\n", bGrab ? "true" : "false" );
			SDL_SetWindowGrab( pWindow, bGrab );

			// force non-fullscreen windows to the foreground if grabbed, so you can't
			//  get your mouse locked to something in the background.
			if ( bGrab && !g_pLauncherMgr->IsWindowFullScreen() )
			{
				SDL_RaiseWindow( pWindow );
			}
		}
	}
}

CSDLMgr::CSDLMgr()
{
	m_Window = NULL;
	Init();
}

InitReturnVal_t CSDLMgr::Init()
{
	SDLAPP_FUNC;

	if (m_Window != NULL)
		return INIT_OK;  // already initialized.

	if (!SDL_WasInit(SDL_INIT_VIDEO))
	{
#ifdef OSX
		// mat_queue_mode 2 presents on a worker. SDL3's default swap path
		// dispatch_syncs NSOpenGLContext updates onto the main thread, so a
		// live window resize deadlocks: main waits for that present, and the
		// present waits for main. This hint keeps the update off the swap.
		// The game links sdl2-compat, which is implemented on SDL3, so set
		// the environment as well as the SDL2 hint entry point.
		setenv( "SDL_MAC_OPENGL_ASYNC_DISPATCH", "1", 1 );
		SDL_SetHintWithPriority( "SDL_MAC_OPENGL_ASYNC_DISPATCH", "1", SDL_HINT_OVERRIDE );
#endif
		if (SDL_Init(SDL_INIT_VIDEO) == -1)
			Error( "SDL_Init(SDL_INIT_VIDEO) failed: %s", SDL_GetError() );

#if defined( DX_TO_GL_ABSTRACTION )
		if ( CommandLine()->FindParm( "-gl_debug" ) )
		{
			SDL_GL_SetAttribute( SDL_GL_CONTEXT_FLAGS, SDL_GL_CONTEXT_DEBUG_FLAG );
		}

#ifndef OSX
		SDL_GL_SetAttribute( SDL_GL_CONTEXT_MAJOR_VERSION, 3 );
		SDL_GL_SetAttribute( SDL_GL_CONTEXT_MINOR_VERSION, 3 );
		SDL_GL_SetAttribute( SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_COMPATIBILITY );
#endif

		if (SDL_GL_LoadLibrary(NULL) == -1)
			Error( "SDL_GL_LoadLibrary(NULL) failed: %s", SDL_GetError() );
#endif
	}

#ifdef OSX
	// sdl2-compat forwards this hint to SDL3. The renderer needs the final
	// drawable before changing its backbuffer, including when entering a Space.
	SDL_SetHintWithPriority( "SDL_VIDEO_SYNC_WINDOW_OPERATIONS", "1", SDL_HINT_OVERRIDE );
#endif
	fprintf(stderr, "SDL video target is '%s'\n", SDL_GetCurrentVideoDriver());
	Msg("SDL video target is '%s'\n", SDL_GetCurrentVideoDriver());

	m_bForbidMouseGrab = true;
	if ( !CommandLine()->FindParm("-nomousegrab") && CommandLine()->FindParm("-mousegrab") )
	{
		m_bForbidMouseGrab = false;
	}

	m_WindowShownAndRaised = false;

	m_bCursorVisible = true;
	m_bSetMouseVisibleCalled = false;
	m_hCursor = NULL;
	m_bSetMouseCursorCalled = false;

	m_bHasFocus = true;
	m_keyModifiers = 0;
	m_keyModifierMask = 0;
	m_mouseButtons = 0;
#if defined( DX_TO_GL_ABSTRACTION )
	m_GLContext = NULL;
	m_readFBO = 0;
	m_displayDB = NULL;
#endif
	m_nWindowRefCount = 0;
	m_Window = NULL;
	m_bFullScreen = false;
	m_SizeWindowFullScreenState = false;
	m_nMouseXDelta = 0;
	m_nMouseYDelta = 0;
	m_ScreenWidth = 0;
	m_ScreenHeight = 0;
	m_renderedWidth = 0;
	m_rendererHeight = 0;
	m_WindowWidth = 0;
	m_WindowHeight = 0;
	m_pixelFormatAttribCount = 0;
	m_lastKnownSwapInterval = kBogusSwapInterval;
	m_lastKnownSwapLimit = -1;
	m_flMouseXScale = 1.0f;
	m_flMouseYScale = 1.0f;

	m_bGotMouseButtonDown = false;
	m_MouseButtonDownTimeStamp = 0;
	m_MouseButtonDownX = 0;
	m_MouseButtonDownY = 0;
		
	m_bExpectSyntheticMouseMotion = false;
	m_nMouseTargetX = 0;
	m_nMouseTargetY = 0;
	m_nWarpDelta = 0;
	m_bRawInput = false;
			
	m_flPrevGLSwapWindowTime = 0.0f;
		
	memset(m_pixelFormatAttribs, '\0', sizeof (m_pixelFormatAttribs));

	int *attCursor = m_pixelFormatAttribs;

	#define SET_GL_ATTR(key,value) \
	    *(attCursor++) = (int) (key); \
	    *(attCursor++) = (int) (value);

	SET_GL_ATTR(SDL_GL_RED_SIZE, 8);
	SET_GL_ATTR(SDL_GL_GREEN_SIZE, 8);
	SET_GL_ATTR(SDL_GL_BLUE_SIZE, 8);
	SET_GL_ATTR(SDL_GL_ALPHA_SIZE, 8);
	SET_GL_ATTR(SDL_GL_DOUBLEBUFFER, 1);

#ifdef OSX
	// A zero profile mask selects the CGL legacy profile.
	SET_GL_ATTR(SDL_GL_CONTEXT_MAJOR_VERSION, 2);
	SET_GL_ATTR(SDL_GL_CONTEXT_MINOR_VERSION, 1);
	SET_GL_ATTR(SDL_GL_CONTEXT_PROFILE_MASK, 0);
	SET_GL_ATTR(SDL_GL_DEPTH_SIZE, 0);
#else
	SET_GL_ATTR(SDL_GL_DEPTH_SIZE, 24);
	SET_GL_ATTR(SDL_GL_STENCIL_SIZE, 8);
#endif

	SET_GL_ATTR(SDL_GL_ACCELERATED_VISUAL, 1);

	#undef SET_GL_ATTR

	m_pixelFormatAttribCount = (attCursor - &m_pixelFormatAttribs[0]) / 2;

	// we need a GL context before we dig down further, since we're calling
	//  GL entry points, but the game hasn't made a window yet. So it's time
	//  to make a window! We make a 640x480 one here, and later, when asked
	//  to really actually make a window, we just resize the one we built here.
	if ( !CreateHiddenGameWindow( "", 640, 480 ) )
		Error( "CreateGameWindow failed" );
	
	SDL_HideWindow( m_Window );
	
	return INIT_OK;
}

bool CSDLMgr::Connect( CreateInterfaceFn factory )
{
	SDLAPP_FUNC;

	return true;
}

void CSDLMgr::Disconnect()
{
	SDLAPP_FUNC;

}

void *CSDLMgr::QueryInterface( const char *pInterfaceName )
{
	SDLAPP_FUNC;
	if ( !Q_stricmp( pInterfaceName, SDLMGR_INTERFACE_VERSION ) )
		return this;
	return NULL;
}

void CSDLMgr::Shutdown()
{
	SDLAPP_FUNC;

	if (gGL && m_readFBO)
		gGL->glDeleteFramebuffersEXT(1, &m_readFBO);
	m_readFBO = 0;

	if ( m_Window )
	{
		// Slam down the window refcount to 1 to guarantee the main GL context and window are killed.
		m_nWindowRefCount = 1;
		DestroyGameWindow();
	}

	SDL_GL_UnloadLibrary();
#ifdef OSX
#ifdef PLATFORM_64BITS
	DetachSDLTestController();
#endif
	if ( s_nTestTextEvent )
	{
		SDL_Event event;
		while ( SDL_PeepEvents( &event, 1, SDL_GETEVENT, s_nTestTextEvent, s_nTestTextEvent ) == 1 )
			delete[] static_cast<char *>( event.user.data1 );
		s_nTestTextEvent = 0;
	}
#endif
	SDL_QuitSubSystem(SDL_INIT_VIDEO);
}

bool CSDLMgr::CreateGameWindow( const char *pTitle, bool bWindowed, int width, int height )
{
	SDLAPP_FUNC;

	// CreateGameWindow is being called. The the game initially calls this with width and height == 0.
	//  But we don't want to show the window until it gets resized to what it should be, so we keep track as to whether
	//  ShowWindow / RaiseWindow has been called yet in here, and if not we do the SDL_ShowWindow in
	//	the MoveWindow() function down below.
	bool bShowWindow = true;
	m_WindowShownAndRaised = false;

	if ( ( width <= 0 ) || ( height <= 0 ) )
	{
		bShowWindow = false;

		// Don't mess with current width, height - use current (or sane defaults).
		uint defaultWidth = 0;
		uint defaultHeight = 0;
		uint defaultRefreshHz = 0; // Not used

		this->GetNativeDisplayInfo( -1, defaultWidth, defaultHeight, defaultRefreshHz );

		if ( 0 == defaultWidth ) defaultWidth = 1024;
		if ( 0 == defaultHeight ) defaultHeight = 768;

		width = m_WindowWidth ? m_WindowWidth : defaultWidth;
		height = m_WindowHeight ? m_WindowHeight : defaultHeight;
	}

	if ( m_Window )
	{
		if ( pTitle )
		{
			SDL_SetWindowTitle( m_Window, pTitle );
		}

#ifdef OSX
		// The engine first calls with 0x0 to attach to the hidden GL window.
		// Leave visibility and fullscreen to the subsequent window adjustment.
		if ( bShowWindow )
		{
			SizeWindow( width, height );
			SetWindowFullScreen( !bWindowed, width, height );
		}
#else
		if ( ( m_bFullScreen != !bWindowed ) ||
			 ( !bWindowed && ( sdl_displayindex.GetInt() != sdl_displayindex_fullscreen.GetInt() ) ) )
		{
			SetWindowFullScreen( !bWindowed, width, height );
		}
		else if ( bShowWindow )
		{
			SizeWindow( width, height );
		}

		if ( bShowWindow )
		{
			SDL_ShowWindow( m_Window );
			SDL_RaiseWindow( m_Window );

			m_WindowShownAndRaised = true;
		}
#endif

		return true;
	}

	if ( CreateHiddenGameWindow( pTitle, width, height ) )
	{
#ifdef OSX
		if ( bShowWindow )
		{
			SizeWindow( width, height );
			SetWindowFullScreen( !bWindowed, width, height );
		}
#else
		SDL_ShowWindow( m_Window );
#endif
		return true;
	}
	else
	{
		return false;
	}
}

bool CSDLMgr::CreateHiddenGameWindow( const char *pTitle, int width, int height )
{
	Assert( !m_Window );
	Assert( !m_bFullScreen );

	m_bFullScreen = false;
#ifdef OSX
	m_nMacDisplayPreference = -1;
#endif
	sdl_displayindex_fullscreen.SetValue( -1 );

#if defined( DX_TO_GL_ABSTRACTION )
	// Set up GL context...
	const int *attrib = m_pixelFormatAttribs;
	for (int i = 0; i < m_pixelFormatAttribCount; i++, attrib += 2)
		SDL_GL_SetAttribute((SDL_GLattr) attrib[0], attrib[1]);
#endif

	// no window yet? Create one now!
	m_nWindowRefCount = 1;

	int x = SDL_WINDOWPOS_CENTERED;
	int y = SDL_WINDOWPOS_CENTERED;
	int flags = SDL_WINDOW_HIDDEN;
#if defined( DX_TO_GL_ABSTRACTION )
	flags |= SDL_WINDOW_OPENGL;
#ifdef OSX
	flags |= SDL_WINDOW_ALLOW_HIGHDPI;
	if ( CommandLine()->FindParm( "-macrenderer_metal" ) )
		flags = ( flags & ~SDL_WINDOW_OPENGL ) | SDL_WINDOW_METAL;
#else
#line 1010
#endif
#endif
	m_Window = SDL_CreateWindow( pTitle, x, y, width, height,  flags );

	if (m_Window == NULL)
		Error( "Failed to create SDL window: %s", SDL_GetError() );
	SetAssertDialogParent( m_Window );

#ifdef OSX

	GLMRendererInfoFields rendererInfo;
	GetDisplayDB()->GetRendererInfo( 0, &rendererInfo );
	//-----------------------------------------------------------------------------------------
	//- enforce minimum system requirements for multiplayer branch (CSS / DOD / TF2) : no GMA950, X3100, or NV G7x.
	if (!CommandLine()->FindParm("-glmnosystemcheck"))	// escape hatch
	{
		if ( rendererInfo.m_osComboVersion < 0x0A0607 )
		{
			Error( "This game requires OS X version 10.6.7 or higher" );
			exit(1);
		}
		// forbidden chipsets
		if ( rendererInfo.m_atiR5xx || rendererInfo.m_intel95x || rendererInfo.m_intel3100 || rendererInfo.m_nvG7x )
		{
			Error( "This game does not support this type of graphics processor" );
			exit(1);
		}
	}
	// Metal (the launcher's decision, MacRendererModule): tometal draws through a CAMetalLayer on this window
	// (SDL_Metal_CreateView); no GL context and no gGL here. The rest of the window state is set up as below.
	if ( CommandLine()->FindParm( "-macrenderer_metal" ) )
	{
		m_WindowWidth = width;
		m_WindowHeight = height;
		m_nMouseTargetX = m_WindowWidth / 2;
		m_nMouseTargetY = m_WindowHeight / 2;
		m_nWarpDelta = Max( m_WindowHeight / 3, 200 );
		return true;
	}
#else
#line 1038
#endif

#if defined( DX_TO_GL_ABSTRACTION )
	m_GLContext = SDL_GL_CreateContext(m_Window);
	if (m_GLContext == NULL)
		Error( "Failed to create GL context: %s", SDL_GetError() );

	SDL_GL_MakeCurrent(m_Window, m_GLContext);

	// !!! FIXME: note for later...we never delete this context anywhere, I think.
	// !!! FIXME:  when we do get around to that, don't forget to delete/NULL gGL!

	static CDynamicFunctionOpenGL< true, const GLubyte *( APIENTRY *)(GLenum name), const GLubyte * > glGetString("glGetString");
	static CDynamicFunctionOpenGL< true, GLvoid ( APIENTRY *)(GLenum pname, GLint *params), GLvoid > glGetIntegerv("glGetIntegerv");

#ifdef DBGFLAG_ASSERT
	const char *pszString = ( const char * )glGetString(GL_VENDOR);
	pszString = ( const char * )glGetString(GL_RENDERER);
	pszString = ( const char * )glGetString(GL_VERSION);
	pszString = ( const char * )glGetString(GL_EXTENSIONS);

	// If we specified -gl_debug, make sure the extension string is present now.
	if ( CommandLine()->FindParm( "-gl_debug" ) )
	{
		Assert( V_strstr(pszString, "GL_ARB_debug_output") );
	}
#endif // DBGFLAG_ASSERT

	gGL = GetOpenGLEntryPoints(VoidFnPtrLookup_GlMgr);
	
	// It is now safe to call any base GL entry point that's supplied by gGL.
	// You still need to explicitly test for extension entry points, though!

	if ( CommandLine()->FindParm( "-gl_dump_strings" ) )
	{
		DebugPrintf("GL_RENDERER: %s\n", (const char *) gGL->glGetString(GL_RENDERER));
		DebugPrintf("GL_VENDOR: %s\n", (const char *) gGL->glGetString(GL_VENDOR));
		DebugPrintf("GL_VERSION: %s\n", (const char *) gGL->glGetString(GL_VERSION));
		const char *exts = (const char *) gGL->glGetString(GL_EXTENSIONS);
		DebugPrintf("GL_EXTENSIONS:%s\n", exts ? "" : NULL);
		if (exts)
		{
			for (const char *ptr = exts; *ptr; ptr++)
				DebugPrintf("%c", *ptr == ' ' ? '\n' : *ptr);
			DebugPrintf("\n");
		}
		DebugPrintf("\n");
	}

	gGL->glGenFramebuffersEXT(1, &m_readFBO);

#ifdef OSX
	int drawableWidth, drawableHeight;
	SDL_GL_GetDrawableSize( m_Window, &drawableWidth, &drawableHeight );
	gGL->glViewport( 0, 0, drawableWidth, drawableHeight );
	gGL->glScissor( 0, 0, drawableWidth, drawableHeight );
#else
	gGL->glViewport(0, 0, width, height);    /* Reset The Current Viewport And Perspective Transformation */
	gGL->glScissor(0, 0, width, height);    /* Reset The Current Viewport And Perspective Transformation */
#endif

	// Blank out the initial window, so we're not looking at uninitialized
	//  video RAM trash until we start proper drawing.
	gGL->glClearColor(0,0,0,0);
	gGL->glClear(GL_COLOR_BUFFER_BIT);
	SDL_GL_SwapWindow(m_Window);
	gGL->glClear(GL_COLOR_BUFFER_BIT);
	SDL_GL_SwapWindow(m_Window);
	gGL->glClear(GL_COLOR_BUFFER_BIT);
	SDL_GL_SwapWindow(m_Window);
#endif // DX_TO_GL_ABSTRACTION

	m_WindowWidth = width;
	m_WindowHeight = height;

	// Update mouse warp targets (dependent on window size).
	m_nMouseTargetX = m_WindowWidth / 2;
	m_nMouseTargetY = m_WindowHeight / 2;
	m_nWarpDelta = Max( m_WindowHeight / 3, 200 );

	return true;
}

#if defined( DX_TO_GL_ABSTRACTION )

PseudoGLContextPtr	CSDLMgr::GetMainContext()
{
	SDLAPP_FUNC;

	return (PseudoGLContextPtr)m_GLContext;
}

PseudoGLContextPtr CSDLMgr::CreateExtraContext()
{
	SDLAPP_FUNC;

	const int *attrib = m_pixelFormatAttribs;
	for (int i = 0; i < m_pixelFormatAttribCount; i++, attrib += 2)
		SDL_GL_SetAttribute((SDL_GLattr) attrib[0], attrib[1]);

	return (PseudoGLContextPtr) SDL_GL_CreateContext(m_Window);
}

void CSDLMgr::DeleteContext( PseudoGLContextPtr hContext )
{
	SDLAPP_FUNC;
	Assert( (SDL_GLContext)hContext != m_GLContext );
	
	// Don't delete the main one.
	if ( (SDL_GLContext)hContext != m_GLContext )
	{
		if ( m_Window )
		{
			SDL_GL_MakeCurrent(m_Window, hContext);
		}
		SDL_GL_DeleteContext((SDL_GLContext) hContext);
	}
}

bool CSDLMgr::MakeContextCurrent( PseudoGLContextPtr hContext )
{
	SDLAPP_FUNC;

	// We only ever have one GL context on Linux at the moment, so don't spam these calls.
	return SDL_GL_MakeCurrent(m_Window, (SDL_GLContext)hContext ) == 0;
}

#endif // DX_TO_GL_ABSTRACTION


int CSDLMgr::GetEvents( CCocoaEvent *pEvents, int nMaxEventsToReturn, bool debugEvent )
{
	SDLAPP_FUNC;

	m_CocoaEventsMutex.Lock();

	CUtlLinkedList<CCocoaEvent,int> &queue = debugEvent ? m_CocoaEvents : m_DebugEvents;

	int nAvailable = queue.Count();
	int nToWrite = MIN( nAvailable, nMaxEventsToReturn );

	CCocoaEvent *pCurEvent = pEvents;
	for ( int i=0; i < nToWrite; i++ )
	{
		int iHead = queue.Head();
		memcpy( pCurEvent, &queue[iHead], sizeof( CCocoaEvent ) );
		queue.Remove( iHead );
		++pCurEvent;
	}

	m_CocoaEventsMutex.Unlock();

	return nToWrite;
}

#ifdef LINUX

int CSDLMgr::PeekAndRemoveKeyboardEvents( bool *pbEsc, bool *pbReturn, bool *pbSpace, bool debugEvent )
{
	SDLAPP_FUNC;

	m_CocoaEventsMutex.Lock();

	int nRead = 0;
	CUtlLinkedList<CCocoaEvent,int> &queue = debugEvent ? m_CocoaEvents : m_DebugEvents;
	int nEvents = queue.Count();

	for ( int iEvent=0; iEvent < nEvents; iEvent++ )
	{
		CCocoaEvent *pEvent = &queue[ iEvent ];

		switch( pEvent->m_EventType )
		{
			case CocoaEvent_KeyDown:
			{
				switch ( pEvent->m_VirtualKeyCode )
				{
				case SDL_SCANCODE_ESCAPE:
					nRead++;
					*pbEsc = true;
					pEvent->m_EventType = CocoaEvent_Deleted;
					break;
				case SDL_SCANCODE_RETURN:
				case SDL_SCANCODE_KP_ENTER:
					nRead++;
					*pbReturn = true;
					pEvent->m_EventType = CocoaEvent_Deleted;
					break;
				case SDL_SCANCODE_SPACE:
					nRead++;
					*pbSpace = true;
					pEvent->m_EventType = CocoaEvent_Deleted;
					break;
				}
			}
		}
	}

	m_CocoaEventsMutex.Unlock();
	return nRead;
}

#endif // LINUX

bool CSDLMgr::IsDebugEvent( CCocoaEvent& event )
{
	SDLAPP_FUNC;

	bool result = false;

	#if GLMDEBUG == 2
		// simple rule for now, if the option key is involved, it's a debug key
		// but only if GLM debugging is level 2 (specifically enabled) so we're
		// not stealing control for normal debug builds
		result |= ( (event.m_EventType == CocoaEvent_KeyDown) && ((event.m_ModifierKeyMask & (1<<eControlKey))!=0) );
	#endif

	return result;
}

	// Set the mouse cursor position.
void CSDLMgr::SetCursorPosition( int x, int y )
{
	SDLAPP_FUNC;

#ifdef OSX
	if ( IsSDLTestInputEnabled() )
		return;
#endif
	SDL_WarpMouseInWindow(m_Window, x, y);
}

void CSDLMgr::PostEvent( const CCocoaEvent &theEvent, bool debugEvent )
{
	SDLAPP_FUNC;

	m_CocoaEventsMutex.Lock();
	
	CUtlLinkedList<CCocoaEvent,int> &queue = debugEvent ? m_CocoaEvents : m_DebugEvents;
	queue.AddToTail( theEvent );
	
	m_CocoaEventsMutex.Unlock();
}

void CSDLMgr::SetMouseVisible( bool bState )
{
	SDLAPP_FUNC;

	// If this is the first time we've been called in this frame or we're setting it to visible, then store it.
	// This is to handle the case where the game toggles the mouse state between visible and !visible 1 billion times
	//	in a frame.
	if ( !m_bSetMouseVisibleCalled || bState )
	{
		m_bCursorVisible = bState;
		m_bSetMouseVisibleCalled = true;
	}
}

void CSDLMgr::SetMouseCursor( SDL_Cursor *hCursor )
{
	SDLAPP_FUNC;

	if ( m_hCursor != hCursor )
	{
		if ( !hCursor )
		{
			// SDL_SetCursor( NULL ) just forces a cursor redraw, so don't ever bother doing that.
			SetMouseVisible( false );
		}
		else
		{
			m_hCursor = hCursor;
		}
		m_bSetMouseCursorCalled = true;
	}
}

void CSDLMgr::OnFrameRendered()
{
	SDLAPP_FUNC;

#ifdef OSX
	const bool bTestInput = IsSDLTestInputEnabled();
#endif

	if ( m_bCursorVisible && m_bSetMouseCursorCalled )
	{
#ifdef OSX
		if ( !bTestInput )
#endif
			SDL_SetCursor( m_hCursor );

		m_bSetMouseCursorCalled = false;
	}

	if ( m_bSetMouseVisibleCalled )
	{


		ConVarRef rawinput( "m_rawinput" );

		
#line 1366

		m_bRawInput = !m_bCursorVisible && rawinput.IsValid() && rawinput.GetBool();
#if defined(__wasi__) || (defined( OSX ) && defined( PLATFORM_64BITS ))
		// Without relative mode the OS cursor keeps moving and is only hidden by the window's
		// cursor rect, so it shows whenever it slips outside the window or over the menu bar
		// or Dock before it is warped back. Relative mode freezes and hides it; the game reads
		// the same motion deltas either way.
		m_bRawInput = !m_bCursorVisible;
#endif

		SDL_bool bWindowGrab = !m_bCursorVisible ? SDL_TRUE : SDL_FALSE;
#ifdef OSX
		// While another app is active (Command-Tab, or the game hidden or minimised) leave the mouse to it: a grab
		// would trap the cursor, and raising the window below would bring the game back in front. Focus regained
		// applies the game's cursor state again.
		const bool bReleaseMouse = !m_bHasFocus;
		if ( bReleaseMouse )
			bWindowGrab = SDL_FALSE;
#endif
#line 1377
		SDL_bool bRelativeMouseMode = bWindowGrab;

		if ( !m_bRawInput )
		{
			if ( m_bForbidMouseGrab )
				bWindowGrab = SDL_FALSE;

			bRelativeMouseMode = SDL_FALSE;
		}

#ifdef OSX
		if ( bTestInput )
		{
			m_bSetMouseVisibleCalled = false;
			static int s_nLastRelativeMode = -1;
			if ( s_nLastRelativeMode != bRelativeMouseMode )
			{
				s_nLastRelativeMode = bRelativeMouseMode;
				Msg( "testinput: relative mouse requested = %d\n", bRelativeMouseMode );
			}
			return;
		}
#endif
		SDL_SetWindowGrab( m_Window, bWindowGrab );
		SDL_SetRelativeMouseMode( bRelativeMouseMode );

#ifdef OSX
		SDL_ShowCursor( ( m_bCursorVisible || bReleaseMouse ) ? 1 : 0 );
#else
#line 1403
		SDL_ShowCursor( m_bCursorVisible ? 1 : 0 );
#endif
#line 1404

		// force non-fullscreen windows to the foreground if grabbed, so you can't get your mouse locked to something in the background.
		if ( bWindowGrab && !m_bFullScreen )
		{
			SDL_RaiseWindow( m_Window );
		}

		m_bSetMouseVisibleCalled = false;
	}
}

#if defined( DX_TO_GL_ABSTRACTION )
void CSDLMgr::ShowPixels( CShowPixelsParams *params )
{
	SDLAPP_FUNC;
	
	tmZone( TELEMETRY_LEVEL0, TMZF_NONE, __FUNCTION__ );

	if (params->m_onlySyncView)
		return;

	int swapInterval	= 0;
	int swapLimit		= 0;

	if (gl_swapdebug.GetInt())
	{
		// just jam through these debug convars every frame
		// but they will be shock absorbed below
			
		swapInterval	= gl_swapinterval.GetInt();
		swapLimit		= gl_swaplimit.GetInt();
	}
	else
	{
		// jam through (sync&limit) = 1 or 0..
		swapInterval	= params->m_vsyncEnable ? 1 : 0;
		swapLimit		= 1; // params->m_vsyncEnable ? 1 : 0;	// no good reason to turn off swap limit in normal user mode

#ifdef OSX
		// only do the funky forced vsync for NV on 10.6.4 and only if the bypass is not turned on
		if (m_force_vsync && (gl_disable_forced_vsync.GetInt()==0))
		{
			swapInterval	= 1;
			swapLimit		= 1;
		}
#else
		if (gl_swaptear.GetInt() && gGL->HasSwapTearExtension())
		{
			// For 0, do nothing. For 1, make it -1.
			swapInterval = -swapInterval;
		}
#endif
	}
		
	// only touch them on changes, or right after a change in windowed/FS state
	if ( (swapInterval!=m_lastKnownSwapInterval) || (swapLimit!=m_lastKnownSwapLimit) )
	{
		
		if (swapInterval!=m_lastKnownSwapInterval)
		{
			// This code hits when we turn on vsync, if we're going to swap tear.
			// We want to do one frame of real vsync to get the engine to sync at the top 
			// of the frame refresh.
			if (swapInterval < 0 && (m_lastKnownSwapInterval == 0 || m_lastKnownSwapInterval == kBogusSwapInterval))  {
				swapInterval = -swapInterval;
			}
#ifdef OSX
			if ( CGLContextObj context = CGLGetCurrentContext() )
			{
				const GLint interval = MAX( 0, swapInterval );
				const CGLError error = CGLSetParameter( context, kCGLCPSwapInterval, &interval );
				if ( error != kCGLNoError )
					Warning( "CGL swap interval: %s\n", CGLErrorString( error ) );
			}
#else
			SDL_GL_SetSwapInterval(swapInterval);
#endif
		}

		m_lastKnownSwapInterval = swapInterval;
		m_lastKnownSwapLimit = swapLimit;

		printf("\n ##### swap interval = %d     swap limit = %d #####\n", m_lastKnownSwapInterval, m_lastKnownSwapLimit );
		fflush(stdout);

	}

#ifdef OSX
	if (!params->m_noBlit)
	{
		int nDrawableWide, nDrawableTall;
		SDL_GL_GetDrawableSize( m_Window, &nDrawableWide, &nDrawableTall );
		if ( nDrawableWide <= 0 || nDrawableTall <= 0 )
			return;

		const GLboolean bScissor = glIsEnabled( GL_SCISSOR_TEST );
		if ( bScissor )
			glDisable( GL_SCISSOR_TEST );

		if ( params->m_useBlit ) // FBO blit path - which is what we *should* be using.  But if the params say no, then don't do it because the ext is not there.
		{
			// bind a quickie FBO to enclose the source texture
			GLuint myreadfb = m_readFBO;

			gGL->glBindFramebufferEXT( GL_READ_FRAMEBUFFER_EXT, myreadfb);
			CheckGLError( __LINE__ );

			gGL->glBindFramebufferEXT( GL_DRAW_FRAMEBUFFER_EXT, 0);		// to the default FB/backbuffer
			CheckGLError( __LINE__ );

			// attach source tex to source FB
			gGL->glFramebufferTexture2DEXT( GL_READ_FRAMEBUFFER_EXT, GL_COLOR_ATTACHMENT0_EXT, GL_TEXTURE_2D, params->m_srcTexName, 0);
			CheckGLError( __LINE__ );

			// blit

			int srcxmin = 0;
			int srcymin = 0;
			int srcxmax = params->m_width;
			int srcymax = params->m_height;

			// normal blit
			int dstxmin = 0;
			int dstymin = 0;
			int dstxmax = nDrawableWide;
			int dstymax = nDrawableTall;

			if (gl_blit_halfx.GetInt())
			{
				// blit right half
				srcxmin += srcxmax/2;
				dstxmin += dstxmax/2;
			}

			if (gl_blit_halfy.GetInt())
			{
				// blit top half
				// er, but top on screen is bottom of GL y coord range
				srcymax /= 2;
				dstymin += dstymax/2;
			}

			// go NEAREST if sizes match
			GLenum filter = ( ((srcxmax-srcxmin)==(dstxmax-dstxmin)) && ((srcymax-srcymin)==(dstymax-dstymin)) ) ? GL_NEAREST : GL_LINEAR;

			// Present the encoded backbuffer without applying another sRGB conversion.
			const GLboolean bSRGB = glIsEnabled( GL_FRAMEBUFFER_SRGB_EXT );
			if ( bSRGB )
				glDisable( GL_FRAMEBUFFER_SRGB_EXT );
			gGL->glBlitFramebufferEXT(
					/* src min and maxes xy xy */ srcxmin, srcymin,				srcxmax,srcymax,
					/* dst min and maxes xy xy */ dstxmin, dstymax,				dstxmax,dstymin,		// note yflip here
					GL_COLOR_BUFFER_BIT, filter );
			if ( bSRGB )
				glEnable( GL_FRAMEBUFFER_SRGB_EXT );
			CheckGLError( __LINE__ );

			// detach source tex
			gGL->glFramebufferTexture2DEXT( GL_READ_FRAMEBUFFER_EXT, GL_COLOR_ATTACHMENT0_EXT, GL_TEXTURE_2D, 0, 0);
			CheckGLError( __LINE__ );

			gGL->glBindFramebufferEXT( GL_READ_FRAMEBUFFER_EXT, 0);
			CheckGLError( __LINE__ );

			gGL->glBindFramebufferEXT( GL_DRAW_FRAMEBUFFER_EXT, 0);		// to the default FB/backbuffer
			CheckGLError( __LINE__ );

		}
		else
		{
			gGL->glViewport( 0, 0, nDrawableWide, nDrawableTall );

			// old blit - gets very dark output with sRGB sources... not good
			bool texing = true;

			gGL->glUseProgram(0);

			glDisable( GL_DEPTH_TEST );
			glDepthMask( GL_FALSE );

			glActiveTexture( GL_TEXTURE0 );

			if (texing)
			{
				Assert( glIsTexture (params->m_srcTexName) );

				glEnable(GL_TEXTURE_2D);
				glBindTexture( GL_TEXTURE_2D, params->m_srcTexName );
				CheckGLError( __LINE__ );

				GLint width;
				glGetTexLevelParameteriv(	GL_TEXTURE_2D,			//target
						0,						//level,
						GL_TEXTURE_WIDTH,		//pname
						&width
						);
				CheckGLError( __LINE__ );
			}
			else
			{
				glBindTexture( GL_TEXTURE_2D, 0 );
				CheckGLError( __LINE__ );

				glDisable( GL_TEXTURE_2D );
				glColor4f( 1.0, 0.0, 0.0, 1.0 );
			}


			// immediate mode is fine for a simple textured quad
			// later if we switch the Valve side to render into an RBO, then this would turn into an FBO blit
			// note, do not check glGetError in between glBegin/glEnd, lol

			// flipped
			float topv = 0.0;
			float botv = 1.0;

			glBegin(GL_QUADS);

			if (texing)
				glTexCoord2f( 0.0, botv );
			glVertex3f		( -1.0, -1.0, 0.0 );

			if (texing)
				glTexCoord2f( 1.0, botv );
			glVertex3f		( 1.0, -1.0, 0.0 );

			if (texing)
				glTexCoord2f( 1.0, topv );
			glVertex3f		( 1.0, 1.0, 0.0 );

			if (texing)
				glTexCoord2f( 0.0, topv );
			glVertex3f		( -1.0, 1.0, 0.0 );
			glEnd();
			CheckGLError( __LINE__ );

			if (texing)
			{
				glBindTexture( GL_TEXTURE_2D, 0 );
				CheckGLError( __LINE__ );

				glDisable(GL_TEXTURE_2D);
			}

		}
		if ( bScissor )
			glEnable( GL_SCISSOR_TEST );
	}
#endif

	if ( gl_finish.GetInt() )
	{
		gGL->glFinish();
	}
	CheckGLError( __LINE__ );

	CFastTimer tm;
	tm.Start();

	SDL_GL_SwapWindow( m_Window );

	m_flPrevGLSwapWindowTime = tm.GetDurationInProgress().GetMillisecondsF();

	CheckGLError( __LINE__ );
}
#endif // DX_TO_GL_ABSTRACTION


#ifdef OSX
const char *CSDLMgr::CheckMacWindow( bool bFullscreen )
{
	if ( ( SDL_GetWindowFlags( m_Window ) & ( SDL_WINDOW_HIDDEN | SDL_WINDOW_MINIMIZED ) ) ||
		!MacSDLWindowIsVisible( m_Window, bFullscreen ) )
		return bFullscreen ? "the native fullscreen window is not visible" : "the window is not visible";

	SDL_Rect windowRect, displayRect;
	SDL_GetWindowPosition( m_Window, &windowRect.x, &windowRect.y );
	SDL_GetWindowSize( m_Window, &windowRect.w, &windowRect.h );
	const int nDisplay = SDL_GetWindowDisplayIndex( m_Window );
	if ( SDL_GetDisplayBounds( nDisplay, &displayRect ) != 0 ||
		!SDL_HasIntersection( &windowRect, &displayRect ) )
		return "the window does not intersect a display";

	return NULL;
}

void CSDLMgr::RecoverMacWindow( int nDisplay, const char *pReason )
{
	if ( nDisplay < 0 || nDisplay >= SDL_GetNumVideoDisplays() )
		nDisplay = 0;
	Warning( "macOS video: falling back to a window on display %d because %s.\n", nDisplay, pReason );
	if ( SDL_SetWindowFullscreen( m_Window, 0 ) != 0 )
		Warning( "macOS video: could not leave fullscreen: %s\n", SDL_GetError() );
	SDL_PumpEvents();
	m_bFullScreen = ( SDL_GetWindowFlags( m_Window ) & SDL_WINDOW_FULLSCREEN ) != 0;
	sdl_displayindex_fullscreen.SetValue( m_bFullScreen ? SDL_GetWindowDisplayIndex( m_Window ) : -1 );
	if ( m_bFullScreen )
		return;

	SDL_Rect bounds;
	if ( SDL_GetDisplayUsableBounds( nDisplay, &bounds ) != 0 )
	{
		nDisplay = 0;
		if ( SDL_GetDisplayUsableBounds( nDisplay, &bounds ) != 0 )
		{
			bounds.w = 1280;
			bounds.h = 720;
		}
	}
	SDL_SetWindowBordered( m_Window, SDL_TRUE );
	SDL_SetWindowSize( m_Window, Min( bounds.w, 1280 ), Min( bounds.h, 720 ) );
	SDL_SetWindowPosition( m_Window, SDL_WINDOWPOS_CENTERED_DISPLAY( nDisplay ),
		SDL_WINDOWPOS_CENTERED_DISPLAY( nDisplay ) );
	if ( !MacSDLWindowIsVisible( m_Window, false ) )
		SDL_HideWindow( m_Window );
	SDL_ShowWindow( m_Window );
	SDL_RaiseWindow( m_Window );
	SDL_PumpEvents();
	m_WindowShownAndRaised = true;
	SDL_GetWindowSize( m_Window, &m_WindowWidth, &m_WindowHeight );
	if ( const char *pFailure = CheckMacWindow( false ) )
		Warning( "macOS video: windowed recovery failed because %s.\n", pFailure );
}

// Centre the window on a display's usable area. bFill sizes it to that area; otherwise it only shrinks to fit.
void CSDLMgr::FitMacWindowToDisplay( int nDisplay, bool bFill )
{
	SDL_Rect area;
	if ( SDL_GetDisplayUsableBounds( nDisplay, &area ) != 0 )
		return;

	const int nTitleBar = MacSDLWindowTitleBarHeight( m_Window );
	const int nAreaTall = Max( 1, area.h - nTitleBar );
	int nWide, nTall;
	SDL_GetWindowSize( m_Window, &nWide, &nTall );
	const int nNewWide = bFill ? area.w : Min( nWide, area.w );
	const int nNewTall = bFill ? nAreaTall : Min( nTall, nAreaTall );
	if ( nNewWide != nWide || nNewTall != nTall )
		SDL_SetWindowSize( m_Window, nNewWide, nNewTall );
	SDL_SetWindowPosition( m_Window, area.x + ( area.w - nNewWide ) / 2, area.y + nTitleBar + ( nAreaTall - nNewTall ) / 2 );
}

// Cocoa can change the window without the game asking: the green button, Control-Command-F and the Window menu
// enter or leave fullscreen, and the player can drag a window to another display. Follow the window, so the
// engine's mode (mat_setvideomode, Video options) and the chosen display (sdl_displayindex) describe what is shown.
void CSDLMgr::SyncMacWindowState()
{
	if ( !m_Window || !m_WindowShownAndRaised )
		return;
	const Uint32 flags = SDL_GetWindowFlags( m_Window );
	if ( flags & ( SDL_WINDOW_HIDDEN | SDL_WINDOW_MINIMIZED ) )
		return;

	const int nDisplay = SDL_GetWindowDisplayIndex( m_Window );
	const bool bFullScreen = ( flags & SDL_WINDOW_FULLSCREEN ) != 0;
	if ( bFullScreen != m_bFullScreen )
	{
		int nWide, nTall;
		SDL_GetWindowSize( m_Window, &nWide, &nTall );
		Msg( "macOS video: the window %s fullscreen on display %d (window %dx%d points).\n",
			bFullScreen ? "entered" : "left", nDisplay, nWide, nTall );
		m_bFullScreen = bFullScreen;
		sdl_displayindex_fullscreen.SetValue( bFullScreen ? nDisplay : -1 );
	}
	if ( nDisplay >= 0 && m_nMacDisplayPreference >= 0 && nDisplay != m_nMacDisplayPreference )
	{
		Msg( "macOS video: the window moved to display %d.\n", nDisplay );
		m_nMacDisplayPreference = nDisplay;
		sdl_displayindex.SetValue( nDisplay );
	}
}
#endif

void CSDLMgr::SetWindowFullScreen( bool bFullScreen, int nWidth, int nHeight )
{
	SDLAPP_FUNC;

#ifdef OSX
	const int nPreference = sdl_displayindex.GetInt();
	const bool bPlaceWindow = nPreference != m_nMacDisplayPreference;
	int nDisplay = bPlaceWindow ? nPreference : SDL_GetWindowDisplayIndex( m_Window );
	if ( nDisplay < 0 || nDisplay >= SDL_GetNumVideoDisplays() )
		nDisplay = 0;

	const bool bMoveFullscreen = bFullScreen && m_bFullScreen &&
		sdl_displayindex_fullscreen.GetInt() != nDisplay;
	if ( m_bFullScreen && ( !bFullScreen || bMoveFullscreen ) )
	{
		if ( SDL_SetWindowFullscreen( m_Window, 0 ) != 0 ||
			( SDL_GetWindowFlags( m_Window ) & SDL_WINDOW_FULLSCREEN ) )
		{
			Warning( "macOS video: the window did not leave fullscreen.\n" );
			return;
		}
		m_bFullScreen = false;
		sdl_displayindex_fullscreen.SetValue( -1 );
	}
	// Apply a changed selection in windowed mode too. Once placed, follow the
	// window if the player drags it to another display before going fullscreen.
	if ( bPlaceWindow && !m_bFullScreen )
	{
		if ( SDL_GetWindowDisplayIndex( m_Window ) != nDisplay )
		{
			FitMacWindowToDisplay( nDisplay, false );
			SDL_PumpEvents();
		}
		if ( SDL_GetWindowDisplayIndex( m_Window ) == nDisplay )
			m_nMacDisplayPreference = nPreference;
	}
	if ( bFullScreen && !m_bFullScreen )
	{
		// Cocoa restores this frame when the player leaves fullscreen with the green button or Control-Command-F.
		// A game that starts fullscreen never had one: the hidden window is still its 640x480 creation size.
		if ( !m_WindowShownAndRaised )
			FitMacWindowToDisplay( nDisplay, true );
		if ( SDL_GetWindowFlags( m_Window ) & SDL_WINDOW_HIDDEN )
		{
			SDL_ShowWindow( m_Window );
			SDL_RaiseWindow( m_Window );
		}
		SDL_PumpEvents();

		const char *pFailure = CheckMacWindow( false );
		if ( !pFailure && SDL_GetWindowDisplayIndex( m_Window ) != nDisplay )
			pFailure = "the window did not move to the requested display";
		if ( !pFailure )
		{
			// SDL2's Cocoa backend and sdl2-compat's synchronous window operations
			// pump the Space transition. Compat drops the SDL3 fullscreen events,
			// so verify the final state rather than using the request's return code.
			if ( SDL_SetWindowFullscreen( m_Window, SDL_WINDOW_FULLSCREEN_DESKTOP ) != 0 )
			{
				Warning( "macOS video: SDL could not enter desktop fullscreen: %s\n", SDL_GetError() );
				pFailure = "SDL rejected desktop fullscreen";
			}
			else
			{
				SDL_PumpEvents();
				if ( !( SDL_GetWindowFlags( m_Window ) & SDL_WINDOW_FULLSCREEN ) )
					pFailure = "the fullscreen transition did not complete";
				else if ( SDL_GetWindowDisplayIndex( m_Window ) != nDisplay )
					pFailure = "fullscreen opened on a different display";
				else
					pFailure = CheckMacWindow( true );
			}
		}

		if ( pFailure )
			RecoverMacWindow( nDisplay, pFailure );
		else
		{
			m_bFullScreen = true;
			m_WindowShownAndRaised = true;
			sdl_displayindex_fullscreen.SetValue( nDisplay );
		}
	}
	UpdateWindowMouseMapping();
#else
	SDL_DisplayMode mode;
	int displayIndex = sdl_displayindex.GetInt();

	if ( bFullScreen )
	{
		if ( SDL_GetDesktopDisplayMode( displayIndex, &mode ) != 0 )
		{
			Assert( 0 );
			SDL_GetDesktopDisplayMode( 0, &mode );
		}

		mode.format = (Uint32)SDL_PIXELFORMAT_RGBX8888;

		m_flMouseXScale = ( float )nWidth / ( float )mode.w;
		m_flMouseYScale = ( float )nHeight / ( float )mode.h;
	}
	else
	{
		mode.format = ( Uint32 )SDL_PIXELFORMAT_RGBX8888;
		mode.refresh_rate = 0;
		mode.w = nWidth;
		mode.h = nHeight;
		mode.driverdata = 0;
		m_flMouseXScale = 1.0f;
		m_flMouseYScale = 1.0f;
	}

	SDL_SetWindowDisplayMode( m_Window, &mode );

	if ( ( m_bFullScreen != bFullScreen ) ||
		 ( bFullScreen && ( sdl_displayindex_fullscreen.GetInt() != displayIndex ) ) )
	{
		if ( bFullScreen )
		{
			int x = 0;
			int y = 0;

			// If we have more than one display, center the window in the one we've been assigned to.
			if ( SDL_GetNumVideoDisplays() > 1 )
			{
				SDL_Rect rect = { 0, 0, 0, 0 };

				SDL_GetDisplayBounds( displayIndex, &rect );

				x = rect.x;
				y = rect.y;
			}

			if ( m_bFullScreen == bFullScreen )
			{
				// TODO: Temporary workaround. SDL doesn't support going fullscreen on one monitor to fullscreen
				// on another. So we switch to windowed here, move our window, then go back fullscreen.
				SDL_SetWindowFullscreen( m_Window, SDL_FALSE );
				ThreadSleep( 15 );
			}

			// Move the window to the upper left of whatever display we're on, then size to fullscreen.
			SDL_SetWindowPosition( m_Window, x, y );
			SizeWindow( nWidth, nHeight );

			sdl_displayindex_fullscreen.SetValue( displayIndex );
		}
		else
		{
			sdl_displayindex_fullscreen.SetValue( -1 );
		}

		SDL_SetWindowFullscreen( m_Window, bFullScreen ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0 );

		m_bFullScreen = bFullScreen;
	}
#endif
}


void CSDLMgr::MoveWindow( int x, int y )
{
	SDLAPP_FUNC;

	SDL_SetWindowPosition(m_Window, x, y);
}

#ifdef OSX
void CSDLMgr::UpdateWindowMouseMapping()
{
	int nWidth, nHeight;
	SDL_GetWindowSize( m_Window, &nWidth, &nHeight );
	if ( nWidth <= 0 || nHeight <= 0 )
		return;

	m_nMouseTargetX = nWidth / 2;
	m_nMouseTargetY = nHeight / 2;
	m_nWarpDelta = Max( nHeight / 3, 200 );
	m_flMouseXScale = m_renderedWidth ? (float)m_renderedWidth / nWidth : 1.0f;
	m_flMouseYScale = m_rendererHeight ? (float)m_rendererHeight / nHeight : 1.0f;
}

void CSDLMgr::MapWindowPoint( int x, int y, int &nRenderX, int &nRenderY )
{
	nRenderX = (int)( x * m_flMouseXScale );
	nRenderY = (int)( y * m_flMouseYScale );
}
#endif

void CSDLMgr::SizeWindow( int width, int tall )
{
	SDLAPP_FUNC;

#ifdef OSX
	const bool bFirstShow = !m_WindowShownAndRaised;
	// Cocoa resizes the window too (leaving fullscreen restores its windowed frame): compare with its real size.
	if ( !m_bFullScreen )
		SDL_GetWindowSize( m_Window, &m_WindowWidth, &m_WindowHeight );
#endif
	if ( ( m_WindowWidth == width ) &&
		 ( m_WindowHeight == tall ) &&
		 ( m_SizeWindowFullScreenState == m_bFullScreen ) &&
		 m_WindowShownAndRaised )
	{
		return;
	}

	// Make sure we don't skip doing a SizeWindow when fullscreen state changes.
	m_SizeWindowFullScreenState = m_bFullScreen;

	m_WindowWidth = width;
	m_WindowHeight = tall;

	// Update mouse warp targets (dependent on window size).
	m_nMouseTargetX = m_WindowWidth / 2;
	m_nMouseTargetY = m_WindowHeight / 2;
	m_nWarpDelta = Max( m_WindowHeight / 3, 200 );

#ifdef OSX
	if ( !m_bFullScreen )
		SDL_SetWindowSize( m_Window, width, tall );
	UpdateWindowMouseMapping();
#else
	SDL_SetWindowSize( m_Window, width, tall );

#if defined( DX_TO_GL_ABSTRACTION )
	gGL->glViewport(0, 0, (GLsizei) width, (GLsizei) tall);
	gGL->glScissor( 0,0, (GLsizei) width, (GLsizei) tall );
#endif
#endif

	// If the Window hasn't been shown yet, show it now.
	if ( !m_WindowShownAndRaised )
	{
		SDL_ShowWindow( m_Window );
		SDL_RaiseWindow( m_Window );

		m_WindowShownAndRaised = true;
	}
	else
	{
		SDL_RaiseWindow( m_Window );
	}
#ifdef OSX
	if ( bFirstShow && !m_bFullScreen )
	{
		SDL_PumpEvents();
		if ( const char *pFailure = CheckMacWindow( false ) )
			RecoverMacWindow( sdl_displayindex.GetInt(), pFailure );
		UpdateWindowMouseMapping();
	}
#endif
}


#ifdef OSX
// Keys pressed as application or window shortcuts, kept from the game until their key-up.
static bool s_bMacShortcutDown[ SDL_NUM_SCANCODES ];

// The app menu's and the system's application and window shortcuts: Command-Q (quit), Command-H and Option-Command-H
// (hide), Command-M (minimise), Control-Command-F (full screen), Command-` (cycle windows), Command-Tab (switch apps).
// Text editing shortcuts such as Command-C and Command-V still reach the game's text fields.
static bool IsMacAppShortcut( const SDL_Keysym &keysym )
{
	if ( !( keysym.mod & KMOD_GUI ) || keysym.scancode >= SDL_NUM_SCANCODES )
		return false;

	switch ( keysym.sym )
	{
	case SDLK_q:
	case SDLK_h:
	case SDLK_m:
	case SDLK_TAB:
		return true;
	case SDLK_f:
		return ( keysym.mod & KMOD_CTRL ) != 0;
	default:
		return keysym.scancode == SDL_SCANCODE_GRAVE;
	}
}
#endif
#line 1978
// key input handler
void CSDLMgr::handleKeyInput( const SDL_Event &event )
{
	SDLAPP_FUNC;

	Assert( ( event.type == SDL_KEYDOWN ) || ( event.type == SDL_KEYUP ) );

#ifdef OSX
	// SDL hands every key to the game before Cocoa runs the menu's key equivalents, so the application and window
	// shortcuts would also press their letter in the game (Command-M the "m" bind, Control-Command-F the flashlight,
	// Command-` the console). Keep those keys from the game, key-up included: the app can be hidden or minimised before
	// the key-up arrives, so the key-up of a key the game never saw pressed is dropped too.
	const SDL_Scancode scancode = event.key.keysym.scancode;
	if ( event.type == SDL_KEYUP )
	{
		if ( scancode < SDL_NUM_SCANCODES && s_bMacShortcutDown[ scancode ] )
		{
			s_bMacShortcutDown[ scancode ] = false;
			return;
		}
	}
	else if ( IsMacAppShortcut( event.key.keysym ) )
	{
		s_bMacShortcutDown[ scancode ] = true;
		if ( event.key.repeat )
			return;

		// Cocoa normally handles Command-Q via its menu. Handle the key event too
		// when SDL delivers it directly to the game window.
		if ( event.key.keysym.sym == SDLK_q && !( event.key.keysym.mod & ( KMOD_SHIFT | KMOD_CTRL | KMOD_ALT ) ) )
		{
			CCocoaEvent quitEvent = {};
			quitEvent.m_EventType = CocoaEvent_AppQuit;
			PostEvent( quitEvent );
		}
		else if ( event.key.keysym.sym == SDLK_TAB && !IsSDLTestInputEnabled() && CommandLine()->FindParm( "-exclusivefs" ) )
		{
			// If we're in exclusive fullscreen mode, and they command-tab, handle
			// that by forcing minimization of the window.
			SDL_MinimizeWindow( m_Window );
		}
		return;
	}
	else if ( scancode < SDL_NUM_SCANCODES )
	{
		s_bMacShortcutDown[ scancode ] = false;
	}
#endif
#line 2007

	const bool bPressed = ( event.type == SDL_KEYDOWN );

	// !!! FIXME: we should be getting text input from a different event...
	CCocoaEvent theEvent;
	theEvent.m_EventType = ( bPressed ) ? CocoaEvent_KeyDown : CocoaEvent_KeyUp;
	theEvent.m_VirtualKeyCode = event.key.keysym.scancode;
	theEvent.m_UnicodeKey = 0;
	theEvent.m_UnicodeKeyUnmodified = 0;

	// Testing for non-qwerty keyboards: work out the key name and use this to
	// calculate the scancode.
	if ( CommandLine()->FindParm( "-nonqwerty" ) )
	{
		const char* keyname = SDL_GetKeyName( event.key.keysym.sym );
		if ( keyname != NULL && strlen( keyname ) == 1) {
			const char c = *keyname;
			if ( c >= 'A' && c <= 'Z' )
			{
				theEvent.m_VirtualKeyCode = SDL_SCANCODE_A + ( c - 'A' );
			}
			else
			{
				switch( c )
				{
					case '=': theEvent.m_VirtualKeyCode = SDL_SCANCODE_EQUALS; break;
					case '-': theEvent.m_VirtualKeyCode = SDL_SCANCODE_MINUS; break;
					case '[': theEvent.m_VirtualKeyCode = SDL_SCANCODE_LEFTBRACKET; break;
					case ']': theEvent.m_VirtualKeyCode = SDL_SCANCODE_RIGHTBRACKET; break;
					case ';': theEvent.m_VirtualKeyCode = SDL_SCANCODE_SEMICOLON; break;
					case '\'': theEvent.m_VirtualKeyCode = SDL_SCANCODE_APOSTROPHE; break;
					case ',': theEvent.m_VirtualKeyCode = SDL_SCANCODE_COMMA; break;
					case '.': theEvent.m_VirtualKeyCode = SDL_SCANCODE_PERIOD; break;
					case '/': theEvent.m_VirtualKeyCode = SDL_SCANCODE_SLASH; break;
				}
			}
		}
	}

	// key modifiers aren't necessarily reliable in all the cases we'd want, so track it ourselves.
	const uint32_t ModCAPSLOCK = (1 << 0);
	const uint32_t ModSHIFTR   = (1 << 1);
	const uint32_t ModSHIFTL   = (1 << 2);
	const uint32_t ModCTRLR    = (1 << 3);
	const uint32_t ModCTRLL    = (1 << 4);
	const uint32_t ModALTR     = (1 << 5);
	const uint32_t ModALTL     = (1 << 6);
	const uint32_t ModGUIR     = (1 << 7);
	const uint32_t ModGUIL     = (1 << 8);

	#define KEYSYMCASE(mod,side,op,key) \
		case SDLK_##side##mod: \
			m_keyModifiers op Mod##mod##side; \
			theEvent.m_VirtualKeyCode = -key; \
			break

	//bool bDropKey = false;
	if (bPressed)
	{
		switch (event.key.keysym.sym)
		{
			KEYSYMCASE(CAPSLOCK,,|=,KEY_CAPSLOCK);
			KEYSYMCASE(SHIFT,R,|=,KEY_RSHIFT);
			KEYSYMCASE(SHIFT,L,|=,KEY_LSHIFT);
			KEYSYMCASE(CTRL,R,|=,KEY_RCONTROL);
			KEYSYMCASE(CTRL,L,|=,KEY_LCONTROL);
			KEYSYMCASE(GUI,R,|=,KEY_RWIN);
			KEYSYMCASE(GUI,L,|=,KEY_LWIN);
			KEYSYMCASE(ALT,R,|=,KEY_RALT);
			KEYSYMCASE(ALT,L,|=,KEY_LALT);
			default: break;  // don't care.
		}
	}
	else
	{
		switch (event.key.keysym.sym)
		{
			KEYSYMCASE(CAPSLOCK,,&= ~,KEY_CAPSLOCK);
			KEYSYMCASE(SHIFT,R,&= ~,KEY_RSHIFT);
			KEYSYMCASE(SHIFT,L,&= ~,KEY_LSHIFT);
			KEYSYMCASE(CTRL,R,&= ~,KEY_RCONTROL);
			KEYSYMCASE(CTRL,L,&= ~,KEY_LCONTROL);
			KEYSYMCASE(GUI,R,&= ~,KEY_RWIN);
			KEYSYMCASE(GUI,L,&= ~,KEY_LWIN);
			KEYSYMCASE(ALT,R,&= ~,KEY_RALT);
			KEYSYMCASE(ALT,L,&= ~,KEY_LALT);
			default: break;  // don't care.
		}
	}

	#undef KEYSYMCASE

	m_keyModifierMask = 0;
	if (m_keyModifiers & ModCAPSLOCK)
		m_keyModifierMask |= (1<<eCapsLockKey);
	if (m_keyModifiers & (ModSHIFTR | ModSHIFTL))
		m_keyModifierMask |= (1<<eShiftKey);
	if (m_keyModifiers & (ModCTRLR | ModCTRLL))
		m_keyModifierMask |= (1<<eControlKey);
	if (m_keyModifiers & (ModALTR | ModALTL))
		m_keyModifierMask |= (1<<eAltKey);
	if (m_keyModifiers & (ModGUIR | ModGUIL))
		m_keyModifierMask |= (1<<eCommandKey);

	theEvent.m_ModifierKeyMask = m_keyModifierMask;

	// make a decision about this event - does it go in the normal evt queue or into the debug queue.
	bool debug = IsDebugEvent( theEvent );

#if GLMDEBUG
	bool bIsShifted = ( ((theEvent.m_ModifierKeyMask & (1<<eCapsLockKey))!=0) || ((theEvent.m_ModifierKeyMask & (1<<eShiftKey))!=0) );
	theEvent.m_UnicodeKeyUnmodified = event.key.keysym.sym;
	if ( bIsShifted )
	{
		switch ( event.key.keysym.sym )
		{
			case '[':
				theEvent.m_UnicodeKeyUnmodified = '{';
				break;
			case ']':
				theEvent.m_UnicodeKeyUnmodified = '}';
				break;
			case 'h':
				theEvent.m_UnicodeKeyUnmodified = 'H';
				break;
			case ',':
				theEvent.m_UnicodeKeyUnmodified = '<';
				break;
			case '.':
				theEvent.m_UnicodeKeyUnmodified = '>';
				break;
		}		
	}
#endif

	PostEvent( theEvent, debug );
}

void CSDLMgr::PumpWindowsMessageLoop()
{
	SDLAPP_FUNC;

#ifdef OSX
	if ( m_Window )
	{
		SyncMacWindowState();
		UpdateWindowMouseMapping();
	}
#endif
	SDL_Event event;
	int nEventsProcessed = 0;
#ifdef OSX
	const bool bTestInput = IsSDLTestInputEnabled();
	while ( nEventsProcessed < 100 && SDL_PollEvent( &event ) )
#else
	while ( SDL_PollEvent(&event) && nEventsProcessed < 100 )
#endif
	{
		nEventsProcessed++;

#ifdef OSX
		if ( bTestInput && s_nTestTextEvent && event.type == s_nTestTextEvent )
		{
			char *pText = static_cast<char *>( event.user.data1 );
			event.type = SDL_TEXTINPUT;
			event.text.windowID = kTestInputWindowId;
			V_strncpy( event.text.text, pText, sizeof( event.text.text ) );
			delete[] pText;
		}
#endif
		switch ( event.type )
		{
			case SDL_MOUSEMOTION:
			{
#ifdef OSX
				if ( bTestInput && event.motion.windowID != kTestInputWindowId )
					break;
#endif
				if ( !m_bHasFocus )
					break;

				// We still handle WM_MOUSEMOVE in CInputSystem for regular mouse events, only raw goes through SDL.
				// This is done in order to maintain legacy mouse behaviour for Windows users.
				if ( IsWindows() && !m_bRawInput )
					break;

				// When SDL_WarpMouseInWindow is called, an SDL_MOUSEMOTION
				// event is sent. We want to ignore such 'synthetic'
				// mouse motion events.
				if ( m_bExpectSyntheticMouseMotion &&
					 event.motion.x == m_nMouseTargetX &&
					 event.motion.y == m_nMouseTargetY )
				{
					m_bExpectSyntheticMouseMotion = false;
					break;
				}

				m_nMouseXDelta += event.motion.xrel;
				m_nMouseYDelta += event.motion.yrel;

				if ( !m_bRawInput && !m_bCursorVisible &&
#ifdef OSX
					!bTestInput &&
#endif
					(event.motion.x < m_nMouseTargetX - m_nWarpDelta ||
					 event.motion.x > m_nMouseTargetX + m_nWarpDelta ||
					 event.motion.y < m_nMouseTargetY - m_nWarpDelta ||
					 event.motion.y > m_nMouseTargetY + m_nWarpDelta) )
				{
					// We have strayed outside of our desired area, so
					// warp the cursor back to the middle of the window.
					SDL_WarpMouseInWindow( m_Window, m_nMouseTargetX, m_nMouseTargetY );
					m_bExpectSyntheticMouseMotion = true;
				}

				CCocoaEvent theEvent;
				theEvent.m_EventType = CocoaEvent_MouseMove;
#ifdef OSX
				MapWindowPoint( event.motion.x, event.motion.y, theEvent.m_MousePos[0], theEvent.m_MousePos[1] );
#else
				theEvent.m_MousePos[0] = event.motion.x * m_flMouseXScale;
				theEvent.m_MousePos[1] = event.motion.y * m_flMouseYScale;
#endif
				theEvent.m_MouseButtonFlags = m_mouseButtons;
				PostEvent( theEvent );
				break;
			}

			case SDL_MOUSEBUTTONUP:
			case SDL_MOUSEBUTTONDOWN:
			{
#ifdef OSX
				if ( bTestInput && event.button.windowID != kTestInputWindowId )
					break;
#endif
				// SDL buttons:
				//  1 = Left button
				//  2 = Middle button
				//  3 = Right button
				//  4 = Wheel Forward		; These events are handled by SDL_MOUSEWHEEL and don't come through here.
				//  5 = Wheel Back			;
				//  6 = Wheel Tilt Left		;
				//  7 = Wheel Tilt Right	;
				//  8 = Browser Back
				//  9 = Browser Forward
				//  10 = Task button (probably similar to Alt-Tab)

				// every other platform does left(1), right(2), middle(3)...
				int button;

				switch( event.button.button )
				{
				case 1:	button = 1; break;
				case 2: button = 3; break;
				case 3: button = 2; break;
				default:
					// For all buttons above 4, map them to 4 & 5 forever. This is because different mice
					//	will use different mappings. Ie, mousewheel mice can do this:
					//    4 = Wheel Forward		; These events are handled by SDL_MOUSEWHEEL and don't come through here.
					//    5 = Wheel Back		;
					//    6 = Wheel Tilt Left	;
					//    7 = Wheel Tilt Right	;
					//    8 = Browser Back
					//    9 = Browser Forward
					//    10 = Task button (probably similar to Alt-Tab)
					// Mice without wheels can do 4/5 as regular 4/5, etc.
					button = 4 + ( event.button.button & 0x1 );
					break;
				}

				const bool bPressed = (event.type == SDL_MOUSEBUTTONDOWN);
				const CocoaMouseButton_t cocoaButton = ( CocoaMouseButton_t )( 1 << (button - 1 ) );

				if (bPressed)
					m_mouseButtons |= cocoaButton;
				else
					m_mouseButtons &= ~cocoaButton;

				bool bDoublePress = false;

				if ( bPressed )
				{
					if ( m_bGotMouseButtonDown &&
						 ( (int)( event.button.timestamp - m_MouseButtonDownTimeStamp ) <= sdl_double_click_time.GetInt() ) &&
						 ( abs( event.button.x - m_MouseButtonDownX ) <= sdl_double_click_size.GetInt() ) &&
						 ( abs( event.button.y - m_MouseButtonDownY ) <= sdl_double_click_size.GetInt() ) )
					{
						bDoublePress = true;
						m_bGotMouseButtonDown = false;
					}
					else
					{
						m_MouseButtonDownTimeStamp = event.button.timestamp;
						m_MouseButtonDownX = event.button.x;
						m_MouseButtonDownY = event.button.y;
						m_bGotMouseButtonDown = true;
					}
				}

				CCocoaEvent theEvent;
				theEvent.m_EventType = (bPressed) ? CocoaEvent_MouseButtonDown : CocoaEvent_MouseButtonUp;
#ifdef OSX
				MapWindowPoint( event.button.x, event.button.y, theEvent.m_MousePos[0], theEvent.m_MousePos[1] );
#else
				theEvent.m_MousePos[0] = event.button.x * m_flMouseXScale;
				theEvent.m_MousePos[1] = event.button.y * m_flMouseYScale;
#endif
				theEvent.m_MouseButtonFlags = m_mouseButtons;
				theEvent.m_nMouseClickCount = bDoublePress ? 2 : 1;
				theEvent.m_MouseButton = cocoaButton;
				PostEvent( theEvent );

				break;
			}

			case SDL_MOUSEWHEEL:
			{
#ifdef OSX
				if ( bTestInput && event.wheel.windowID != kTestInputWindowId )
					break;
#endif
				int scroll = event.wheel.y;
#if defined( OSX ) && SDL_VERSION_ATLEAST( 2, 0, 18 )
				// sdl2-compat preserves the float but loses integer wheel steps
				// on a pushed SDL2 event's round trip through SDL3.
				if ( bTestInput )
					scroll = static_cast<int>( event.wheel.preciseY );
#endif
				if ( scroll )
				{
					CCocoaEvent theEvent;
					theEvent.m_EventType = CocoaEvent_MouseScroll;
					theEvent.m_MousePos[0] = scroll;
					theEvent.m_MousePos[1] = scroll;
					PostEvent( theEvent );
				}
				break;
			}

			case SDL_WINDOWEVENT:
				switch (event.window.event)
				{
					case SDL_WINDOWEVENT_EXPOSED:
					{
						/*if ( ev.xexpose.count > 0 )
							break; // multiple expose events queued
						EVENT_LOG( "Got event Expose\n" );
						int iPanel = m_mapWindowToVPanel.Find( ev.xexpose.window );
						if ( iPanel != m_mapWindowToVPanel.InvalidIndex() )
							drawVGUI( m_pXDisplay, ev.xexpose.window, m_mapWindowToVPanel[ iPanel ], m_GLContext );
						m_mapSentInvalidate.RemoveAll();*/
						break;
					}
#ifdef OSX
					case SDL_WINDOWEVENT_SIZE_CHANGED:
					case SDL_WINDOWEVENT_DISPLAY_CHANGED:
						if ( m_Window && event.window.windowID == SDL_GetWindowID( m_Window ) )
							UpdateWindowMouseMapping();
						break;
#endif
					case SDL_WINDOWEVENT_FOCUS_GAINED:
					{
#ifdef OSX
						if ( bTestInput && event.window.windowID != kTestInputWindowId )
							break;
#endif
						m_bHasFocus = true;
#ifdef OSX
						// Grab, relative mode and the hidden cursor were released with the focus (OnFrameRendered).
						m_bSetMouseVisibleCalled = true;
						if ( !bTestInput )
#endif
#line 2374
							SDL_ShowCursor( m_bCursorVisible ? 1 : 0 );
						CCocoaEvent theEvent;
						theEvent.m_EventType = CocoaEvent_AppActivate;
						theEvent.m_ModifierKeyMask = 1;
						PostEvent( theEvent );
						break;
					}
					case SDL_WINDOWEVENT_FOCUS_LOST:
					{
#ifdef OSX
						if ( bTestInput && event.window.windowID != kTestInputWindowId )
							break;
#endif
						m_bHasFocus = false;
#ifdef OSX
						// Cocoa can switch apps before sending the modifier key-up.
						// The input system releases buttons on deactivation, but
						// these fields also control whether text gets through.
						m_keyModifiers = 0;
						m_keyModifierMask = 0;
						m_mouseButtons = 0;
						m_bGotMouseButtonDown = false;
						m_nMouseXDelta = m_nMouseYDelta = 0;
						m_bExpectSyntheticMouseMotion = false;
						// Releases grab and relative mode (OnFrameRendered).
						m_bSetMouseVisibleCalled = true;
						if ( !bTestInput )
#endif
#line 2400
							SDL_ShowCursor( 1 );
						CCocoaEvent theEvent;
						theEvent.m_EventType = CocoaEvent_AppActivate;
						theEvent.m_ModifierKeyMask = 0;
						PostEvent( theEvent );
						break;
					}
					case SDL_WINDOWEVENT_LEAVE:
					{
#ifdef OSX
						if ( bTestInput )
							break;
#endif
						if ( !IsWindows() && !m_bRawInput && !m_bCursorVisible && m_bHasFocus )
						{
							// If the cursor is not visible and the mouse
							// cursor somehow manages to escape the window
							// warp it back to the middle of the window.
							SDL_WarpMouseInWindow( m_Window, m_nMouseTargetX, m_nMouseTargetY );
							m_bExpectSyntheticMouseMotion = true;
						}
						break;
					}
				}
				break;

			case SDL_KEYUP:
			case SDL_KEYDOWN:
#ifdef OSX
				if ( bTestInput && event.key.windowID != kTestInputWindowId )
					break;
#endif
				handleKeyInput(event);
				break;

			case SDL_TEXTINPUT:
			{
#ifdef OSX
				if ( bTestInput && event.text.windowID != kTestInputWindowId )
					break;
#endif
				char *text = event.text.text;

				if ( text && text[ 0 ] )
				{
					wchar_t WBuf[ SDL_TEXTINPUTEVENT_TEXT_SIZE + 1 ];
					WBuf[ 0 ] = 0;
					V_UTF8ToUnicode( text, WBuf, sizeof( WBuf ) );

					for ( int i = 0; i < SDL_TEXTINPUTEVENT_TEXT_SIZE; i++ )
					{
						wchar_t ch = WBuf[ i ];
						if ( ch == '\0' )
							break;

						CCocoaEvent theEvent;
						theEvent.m_EventType = CocoaEvent_KeyDown;
						theEvent.m_VirtualKeyCode = 0;
						theEvent.m_UnicodeKey = ch;
						theEvent.m_UnicodeKeyUnmodified = ch;
						theEvent.m_ModifierKeyMask = m_keyModifierMask;
						PostEvent( theEvent, false );

						theEvent.m_EventType = CocoaEvent_KeyUp;
						theEvent.m_VirtualKeyCode = 0;
						theEvent.m_UnicodeKey = 0;
						theEvent.m_UnicodeKeyUnmodified = 0;
						theEvent.m_ModifierKeyMask = m_keyModifierMask;
						PostEvent( theEvent, false );
					}
				}
				break;
			}

#if defined( OSX ) && defined( PLATFORM_64BITS )
			case SDL_CONTROLLERAXISMOTION:
				if ( s_pTestController )
					Msg( "testinput_pad: axis %s = %d\n",
						SDL_GameControllerGetStringForAxis( static_cast<SDL_GameControllerAxis>( event.caxis.axis ) ),
						event.caxis.value );
				break;

			case SDL_CONTROLLERBUTTONDOWN:
			case SDL_CONTROLLERBUTTONUP:
				if ( s_pTestController )
					Msg( "testinput_pad: button %s = %d\n",
						SDL_GameControllerGetStringForButton( static_cast<SDL_GameControllerButton>( event.cbutton.button ) ),
						event.cbutton.state );
				break;
#endif

			case SDL_QUIT:
			{
				CCocoaEvent theEvent;
				theEvent.m_EventType = CocoaEvent_AppQuit;
				PostEvent( theEvent );
				break;
			}

			default:
				break;
		}
	}
}

void CSDLMgr::IncWindowRefCount()
{
	if ( !m_Window )
		return;

	m_nWindowRefCount++;
}

void CSDLMgr::DecWindowRefCount()
{
	if ( !m_Window )
		return;

	Assert( m_nWindowRefCount >= 1 );
	if ( !m_nWindowRefCount )
		return;

	m_nWindowRefCount--;

	if ( !m_nWindowRefCount )
	{
#if defined( DX_TO_GL_ABSTRACTION )
		if ( m_Window )
		{
			SDL_GL_MakeCurrent( m_Window, m_GLContext );
		}

		if ( gGL && m_readFBO )
		{
			gGL->glDeleteFramebuffersEXT( 1, &m_readFBO );
		}
		m_readFBO = 0;
								
		SDL_GL_DeleteContext( m_GLContext );
#if !defined( OSX ) && defined( DBGFLAG_ASSERT )
		// Clear the GL entrypoint pointers, ensuring we crash if someone tries to call GL after we delete the context.
		Msg( "%s: Calling ClearOpenGLEntryPoints. Should crash if someone calls GL after this.\n", __FUNCTION__ );
		ClearOpenGLEntryPoints();
#endif

		m_GLContext = NULL;
#endif // DX_TO_GL_ABSTRACTION

		SDL_SetWindowFullscreen(m_Window, SDL_FALSE);  // just in case.
#ifdef OSX
		if ( !IsSDLTestInputEnabled() )
#endif
			SDL_SetWindowGrab(m_Window, SDL_FALSE);  // just in case.
		SDL_DestroyWindow(m_Window);
		m_Window = NULL;
		SetAssertDialogParent( NULL );
	}
}

void CSDLMgr::DestroyGameWindow()
{
	SDLAPP_FUNC;

	if ( m_Window )
	{
		DecWindowRefCount();
	}
}

void CSDLMgr::SetApplicationIcon( const char *pchAppIconFile )
{
	SDLAPP_FUNC;

	SDL_Surface *icon = SDL_LoadBMP(pchAppIconFile);
	if (icon)
	{
		SDL_SetWindowIcon(m_Window, icon);
		SDL_FreeSurface(icon);
	}
}

void CSDLMgr::GetMouseDelta( int &x, int &y, bool bIgnoreNextMouseDelta )
{
	SDLAPP_FUNC;

	x = m_nMouseXDelta;
	y = m_nMouseYDelta;

	m_nMouseXDelta = m_nMouseYDelta = 0;
}

//  Returns the resolution of the nth display. 0 is the default display.
//
void CSDLMgr::GetNativeDisplayInfo( int nDisplay, uint &nWidth, uint &nHeight, uint &nRefreshHz )
{
#ifdef OSX
	if ( nDisplay == -1 )
		nDisplay = sdl_displayindex.GetInt();

	SDL_Rect bounds;
	SDL_DisplayMode mode;
	if ( SDL_GetDisplayBounds( nDisplay, &bounds ) != 0 )
	{
		nDisplay = 0;
		if ( SDL_GetDisplayBounds( nDisplay, &bounds ) != 0 )
		{
			nWidth = nHeight = nRefreshHz = 0;
			return;
		}
	}

	// Window geometry is in points. Use the drawable for native render pixels.
	nWidth = bounds.w;
	nHeight = bounds.h;
	nRefreshHz = SDL_GetDesktopDisplayMode( nDisplay, &mode ) == 0 ? mode.refresh_rate : 0;
#else
	SDL_DisplayMode mode;

	if ( nDisplay == -1 )
	{
		if ( g_bSDLDisplayindexSet )
		{
			nDisplay = sdl_displayindex.GetInt();
		}
		else
		{
			// sdl_displayindex hasn't been parsed yet. This can happen in CMaterialSystem::ModInit()
			//	before the config files have been read, etc. So in this case, just grab the largest
			//	display we can find and return with that.
			int Width, Height;
			nDisplay = GetLargestDisplaySize( Width, Height );
		}
	}

	if ( SDL_GetDesktopDisplayMode( nDisplay, &mode ) != 0 )
	{
		Assert( 0 );
		SDL_GetDesktopDisplayMode( 0, &mode );
	}

	nRefreshHz = mode.refresh_rate;
	nWidth = mode.w;
	nHeight = mode.h;
#endif
}


void CSDLMgr::RenderedSize( uint &width, uint &height, bool set )
{
	SDLAPP_FUNC;

	if (set)
	{
		m_renderedWidth = width;
		m_rendererHeight = height;	// latched from NotifyRenderedSize
	}
	else
	{
		width = m_renderedWidth;
		height = m_rendererHeight;
	}
}

#ifdef OSX
CON_COMMAND( mat_hidpi_info, "Print Mac window and backbuffer sizes and map an optional SDL point to render pixels." )
{
	if ( !g_pLauncherMgr )
		return;
	SDL_Window *pWindow = static_cast<SDL_Window *>( g_pLauncherMgr->GetWindowRef() );
	if ( !pWindow )
		return;

	int nWide, nTall;
	uint nDrawableWide, nDrawableTall, nRenderWide, nRenderTall;
	SDL_GetWindowSize( pWindow, &nWide, &nTall );
	g_pLauncherMgr->DisplayedSize( nDrawableWide, nDrawableTall );
	g_pLauncherMgr->RenderedSize( nRenderWide, nRenderTall, false );
	const Uint32 flags = SDL_GetWindowFlags( pWindow );
	Msg( "Display %d: window %dx%d points, drawable %ux%u pixels, backbuffer %ux%u pixels, SDL flags 0x%x\n",
		SDL_GetWindowDisplayIndex( pWindow ), nWide, nTall, nDrawableWide, nDrawableTall,
		nRenderWide, nRenderTall, flags );
	if ( args.ArgC() == 3 && nWide > 0 && nTall > 0 )
	{
		const int x = Q_atoi( args[1] ), y = Q_atoi( args[2] );
		int nRenderX, nRenderY;
		static_cast<CSDLMgr *>( g_pLauncherMgr )->MapWindowPoint( x, y, nRenderX, nRenderY );
		Msg( "Point %d,%d maps to backbuffer %d,%d\n", x, y, nRenderX, nRenderY );
	}
}
#endif

void CSDLMgr::DisplayedSize( uint &width, uint &height ) 
{
	SDLAPP_FUNC;

	int w, h;
#ifdef OSX
	SDL_GL_GetDrawableSize(m_Window, &w, &h);
#else
	SDL_GetWindowSize(m_Window, &w, &h);
#endif
	width = (uint) w;
	height = (uint) h;
}

void CSDLMgr::GetStackCrawl( CStackCrawlParams *params )
{
	SDLAPP_FUNC;
}

void CSDLMgr::WaitUntilUserInput( int msSleepTime )
{
	SDLAPP_FUNC;

	SDL_WaitEventTimeout(NULL, msSleepTime);
}

//===============================================================================

void CSDLMgr::SetGammaRamp( const uint16 *pRed, const uint16 *pGreen, const uint16 *pBlue )
{
	if ( m_Window )
	{
		int nResult = SDL_SetWindowGammaRamp( m_Window, pRed, pGreen, pBlue );
		
		if ( nResult != 0 )
		{
			ConMsg( "SDL_SetWindowGammaRamp failed: %d\n", nResult );
		}
	}
}

//===============================================================================

#if defined( DX_TO_GL_ABSTRACTION )
void CSDLMgr::GetDesiredPixelFormatAttribsAndRendererInfo( uint **ptrOut, uint *countOut, GLMRendererInfoFields *rendInfoOut )
{
	SDLAPP_FUNC;

	Assert( m_pixelFormatAttribCount > 0 );

	if (ptrOut) *ptrOut = (uint *) m_pixelFormatAttribs;
	if (countOut) *countOut = m_pixelFormatAttribCount;
	if (rendInfoOut)
	{
		GLMDisplayDB *db = GetDisplayDB();
#ifdef OSX
		*rendInfoOut = db->m_renderers->Head()->m_info;
#else
		*rendInfoOut = db->m_renderer.m_info;
#endif
	}
}



GLMDisplayMode::GLMDisplayMode( uint width, uint height, uint refreshHz )
{
	SDLAPP_FUNC;

	Init( width, height, refreshHz );
}

GLMDisplayMode::~GLMDisplayMode()
{
	SDLAPP_FUNC;
	// empty
}

void GLMDisplayMode::Init( uint width, uint height, uint refreshHz )
{
	SDLAPP_FUNC;

	m_info.m_modePixelWidth = width;
	m_info.m_modePixelHeight = height;
	m_info.m_modeRefreshHz = refreshHz;
}

void GLMDisplayMode::Dump( int which )
{
	SDLAPP_FUNC;

	GLMPRINTF(("\n             # %-2d  width=%-4d  height=%-4d  refreshHz=%-2d",
			   which, m_info.m_modePixelWidth, m_info.m_modePixelHeight, m_info.m_modeRefreshHz ));
}

GLMDisplayDB *CSDLMgr::GetDisplayDB( void )
{
	SDLAPP_FUNC;

	if ( !m_displayDB )
	{
		m_displayDB = new GLMDisplayDB;		// creating the DB object does not do much other than init it to a good state.
		m_displayDB->Populate();			// populate the tree
#if defined( OSX )
		// side effect: we fill in m_force_vsync..
		{
			GLMRendererInfoFields	info;
			m_displayDB->GetRendererInfo( 0, &info );

			// m_leopard = (info.m_osComboVersion < 0x000A0600);

			m_force_vsync = info.m_badDriver1064NV;		// just force it if it's the bum NV driver
		}
#endif
	}
	return m_displayDB;
}

#ifndef OSX
# include "glmdisplaydb_linuxwin.inl"
#endif


#endif // DX_TO_GL_ABSTRACTION

#endif  // !DEDICATED

