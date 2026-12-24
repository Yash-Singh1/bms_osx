//========= Copyright Crowbar Collective, All rights reserved. ============//
//
// Purpose: The Qt Quick UI instance: offscreen scene, input forwarding and engine callbacks
//
//===========================================================================//

#if defined( _WIN32 ) && defined( _M_IX86 )
// MSVC emits Qt imports in declaration order. Include these before the project headers.
#include <QMutex>
#include <QMap>
#include <QDebug>
#include <QThread>
#include <QGuiApplication>
#include <QOpenGLContext>
#include <QOffscreenSurface>
#include <QQmlEngine>
#include <QQuickRenderControl>
#include <QQuickWindow>
#include <QWaitCondition>
#include <QTimer>
#include <QDateTime>
#include <QJsonDocument>
#include <QJsonObject>
#endif

#include "BlackMesaUIInstance.h"
#include "BlackMesaUI.h"
#include "BlackMesaUIRenderer.h"
#include "BlackMesaUIEngineClient.h"
#include "BlackMesaQuickImageProvider.h"
#include "BlackMesaUINetworkAccessManager.h"
#include "BlackMesaEngineKeyCodes.h"
#include "IProxyUIEngineClient.h"
#ifdef Q_OS_MAC
#include "BlackMesaUIMacDisplays.h"
#endif

#include <QGuiApplication>
#if defined( Q_OS_WIN ) && !defined( _WIN64 )
#include <QtPlatformHeaders/QWindowsWindowFunctions>
#endif
#include <QThread>
#include <QTimer>
#include <QElapsedTimer>
#include <QDateTime>
#include <QMouseEvent>
#include <QKeyEvent>
#include <QWheelEvent>
#include <QFocusEvent>
#include <QDebug>
#include <QJsonDocument>
#include <QJsonObject>
#include <QOpenGLContext>
#include <QOffscreenSurface>
#include <QSurfaceFormat>
#include <QQmlEngine>
#include <QQmlComponent>
#include <QQmlError>
#include <QQuickItem>
#include <QQuickWindow>
#include <QQuickRenderControl>
#ifdef Q_OS_MAC
#include <QCursor>
#include <QPixmapCache>
#include "cocoa_gl_context.h"
#elif !defined( Q_OS_WIN )
#include <QtPlatformHeaders/QGLXNativeContext>
#include <GL/glx.h>
#endif

#include <QVector>
#include <locale.h>

#undef KeyPress
#undef KeyRelease
#undef FocusIn

static const QEvent::Type UPDATE = QEvent::Type( QEvent::User + 4 );

static QGuiApplication *s_guiApplicationReference;
static int s_qtArgc = 0;
static QVector<QByteArray> s_qtArgStorage;
static QVector<char *> s_qtArgv;
#ifdef Q_OS_MAC

// QML sees input and hover only after the deferred deletes (OSX).
//
// A page that the router destroys (a tab change at the end of its transition, or the switch to the empty route
// when the menu closes) loses its QML context at once, but its objects only go at the next deferred delete.
// BlackMesaUtils (utils.qml) can still hold them as the selection and in its navigation list. A key, mouse or hover
// event in between runs updateCurrentUISelection(), which sets the state of such an item (an options row):
// QQuickPropertyChanges::actions() then reads qmlEngine() of the context-less object and crashes on null
// (QtQuick QQuickPropertyChanges::actions()+1192, address 0x10: the Video settings page on 2026-12-04, Blue Shift's
// Options tabs on 2026-12-13).
//
// On Linux the navigation never holds such an item: utils.qml scans only the router's current page, which it
// finds with /^QQuickStackView/ on String(item), and Qt 5.9 names the router's class QQuickStackView_QML_<n>.
// Qt 5.15 gives the root of every QML file a class of its own, named after the file (QtQuick.Controls'
// StackView.qml), so here the router is StackView_QMLTYPE_<n>_QML_<n>. The scan then also takes the pages under
// and leaving the router, and the guard in updateCurrentUISelection keeps a selection from a dying page.
//
// The Mac also runs Qt at other times. The Cocoa run loop delivers Qt's posted events and timers whenever the
// engine pumps AppKit events, and inside requestImageData's processEvents() it can fire a timer (the animation
// tick that ends a route transition and destroys the old page) before the input that is still posted and before
// the UPDATE whose polishItems() sends Qt's synthetic hover. So:
// - BlackMesaUIInputGate holds the input events that would be delivered outside requestImageData, and
//   requestImageData sends them after the deferred deletes;
// - input delivered inside requestImageData, and polishSyncAndRender, first flush the deferred deletes.
static bool s_bDeliveringFrame = false;
static QList<QEvent *> s_heldInputEvents;

class BlackMesaUIInputGate : public QObject
{
public:
	explicit BlackMesaUIInputGate( QObject *pParent ) : QObject( pParent ) {}

protected:
	bool eventFilter( QObject *pWatched, QEvent *pEvent ) override
	{
		if ( s_bDeliveringFrame )
		{
			switch ( pEvent->type() )
			{
			case QEvent::MouseMove:
			case QEvent::MouseButtonPress:
			case QEvent::MouseButtonRelease:
			case QEvent::MouseButtonDblClick:
			case QEvent::KeyPress:
			case QEvent::KeyRelease:
			case QEvent::Wheel:
				QCoreApplication::sendPostedEvents( 0, QEvent::DeferredDelete );
				break;
			default:
				break;
			}
			return QObject::eventFilter( pWatched, pEvent );
		}

		QEvent *pHeld = nullptr;
		switch ( pEvent->type() )
		{
		case QEvent::MouseMove:
		case QEvent::MouseButtonPress:
		case QEvent::MouseButtonRelease:
		case QEvent::MouseButtonDblClick:
		{
			QMouseEvent *pMouse = static_cast<QMouseEvent *>( pEvent );
			pHeld = new QMouseEvent( pMouse->type(), pMouse->localPos(), pMouse->windowPos(), pMouse->screenPos(),
				pMouse->button(), pMouse->buttons(), pMouse->modifiers() );
			break;
		}
		case QEvent::KeyPress:
		case QEvent::KeyRelease:
		{
			QKeyEvent *pKey = static_cast<QKeyEvent *>( pEvent );
			pHeld = new QKeyEvent( pKey->type(), pKey->key(), pKey->modifiers(), pKey->text(), pKey->isAutoRepeat(), pKey->count() );
			break;
		}
		case QEvent::Wheel:
		{
			QWheelEvent *pWheel = static_cast<QWheelEvent *>( pEvent );
			pHeld = new QWheelEvent( pWheel->position(), pWheel->globalPosition(), pWheel->pixelDelta(), pWheel->angleDelta(),
				pWheel->buttons(), pWheel->modifiers(), pWheel->phase(), pWheel->inverted() );
			break;
		}
		default:
			return QObject::eventFilter( pWatched, pEvent );
		}

		// The engine only sends input while the menu is up, but don't let a stuck queue grow without bound.
		if ( s_heldInputEvents.size() >= 512 )
			delete s_heldInputEvents.takeFirst();
		s_heldInputEvents.append( pHeld );
		return true;
	}
};
#endif
#line 53

BlackMesaUIInstance *BlackMesaUIInstance::s_lastCreatedInstanceReference;

bool BlackMesaUIInstance::isInitialized() const
{
	return m_bInitialized;
}

bool BlackMesaUIInstance::requiresImageDataUpdate() const
{
	return m_bInitialized;
}

void BlackMesaUIInstance::requestUpdate()
{
	if ( m_bInitialized && !m_bUpdateRequested )
	{
		m_bUpdateRequested = true;
		QCoreApplication::postEvent( this, new QEvent( UPDATE ) );
	}
}

bool BlackMesaUIInstance::requestImageData()
{
#ifdef Q_OS_MAC
	// Saved and restored, so a nested call (a handler that paints the UI) doesn't open the gate early.
	const bool bWasDeliveringFrame = s_bDeliveringFrame;
	s_bDeliveringFrame = true;
	QCoreApplication::sendPostedEvents( 0, QEvent::DeferredDelete );
	// Input the Cocoa run loop would have delivered between frames (BlackMesaUIInputGate), in order, each
	// after the objects of pages destroyed by the one before it are gone.
	QList<QEvent *> held;
	held.swap( s_heldInputEvents );
	while ( !held.isEmpty() )
	{
		QEvent *pEvent = held.takeFirst();
		QCoreApplication::sendEvent( m_pQuickWindow, pEvent );
		delete pEvent;
		QCoreApplication::sendPostedEvents( 0, QEvent::DeferredDelete );
	}
	requestUpdate();
	QCoreApplication::processEvents();
	QCoreApplication::sendPostedEvents( 0, QEvent::DeferredDelete );
	s_bDeliveringFrame = bWasDeliveringFrame;
	return false;
#else
#line 77
	QCoreApplication::sendPostedEvents( 0, QEvent::DeferredDelete );
	requestUpdate();
	QCoreApplication::processEvents();
	QCoreApplication::sendPostedEvents( 0, QEvent::DeferredDelete );
	return false;
#endif
#line 82
}

void BlackMesaUIInstance::onCursorMoved( int x, int y )
{
	if ( Q_UNLIKELY( !m_bInitialized ) )
		return;

	m_cursorPosition.setX( x );
	m_cursorPosition.setY( y );
	QCoreApplication::postEvent( m_pQuickWindow, new QMouseEvent( QEvent::MouseMove, m_cursorPosition, m_cursorPosition, Qt::NoButton, m_mouseButtons, Qt::NoModifier ) );
}

void BlackMesaUIInstance::onMousePressed( int code )
{
	if ( Q_UNLIKELY( !m_bInitialized ) )
		return;

	Qt::MouseButton button = (Qt::MouseButton)translateSourceEngineKeyCode( code );
	m_mouseButtons |= button;
	QCoreApplication::postEvent( m_pQuickWindow, new QMouseEvent( QEvent::MouseButtonPress, m_cursorPosition, m_cursorPosition, button, m_mouseButtons, m_keyboardModifiers ) );
}

void BlackMesaUIInstance::onMouseDoublePressed( int code )
{
	if ( Q_UNLIKELY( !m_bInitialized ) )
		return;

	Qt::MouseButton button = (Qt::MouseButton)translateSourceEngineKeyCode( code );
	m_mouseButtons |= button;
	QCoreApplication::postEvent( m_pQuickWindow, new QMouseEvent( QEvent::MouseButtonPress, m_cursorPosition, m_cursorPosition, button, m_mouseButtons, m_keyboardModifiers ) );
	QCoreApplication::postEvent( m_pQuickWindow, new QMouseEvent( QEvent::MouseButtonDblClick, m_cursorPosition, m_cursorPosition, button, m_mouseButtons, m_keyboardModifiers ) );
	m_mouseButtons &= ~button;
	QCoreApplication::postEvent( m_pQuickWindow, new QMouseEvent( QEvent::MouseButtonRelease, m_cursorPosition, m_cursorPosition, button, m_mouseButtons, m_keyboardModifiers ) );
}

void BlackMesaUIInstance::onMouseReleased( int code )
{
	if ( Q_UNLIKELY( !m_bInitialized ) )
		return;

	Qt::MouseButton button = (Qt::MouseButton)translateSourceEngineKeyCode( code );
	m_mouseButtons &= ~button;
	QCoreApplication::postEvent( m_pQuickWindow, new QMouseEvent( QEvent::MouseButtonRelease, m_cursorPosition, m_cursorPosition, button, m_mouseButtons, m_keyboardModifiers ) );
}

void BlackMesaUIInstance::onMouseWheeled( int delta )
{
	if ( Q_UNLIKELY( !m_bInitialized ) )
		return;

#ifdef Q_OS_MAC
	QCoreApplication::postEvent( m_pQuickWindow, new QWheelEvent(
		m_cursorPosition, QCursor::pos(), QPoint(), QPoint( 0, delta * 120 ),
		m_mouseButtons, m_keyboardModifiers, Qt::NoScrollPhase, false ) );
#else
	QCoreApplication::postEvent( m_pQuickWindow, new QWheelEvent( m_cursorPosition, delta * 120, m_mouseButtons, m_keyboardModifiers ) );
#endif
}

void BlackMesaUIInstance::onDisconnectedFromServer()
{
	m_nRepeatKey = Qt::Key_unknown;
	m_pKeyRepeatTimer->stop();
	m_pPublicEngineClient->updateSessionProperties();
	m_pPublicEngineClient->updateInterfaceProperties();
	emit m_pPublicEngineClient->disconnectedFromServer();
}

void BlackMesaUIInstance::onGameUIActiaved()
{
	m_nRepeatKey = Qt::Key_unknown;
	m_pKeyRepeatTimer->stop();
	m_pPublicEngineClient->updateInterfaceProperties();
	emit m_pPublicEngineClient->gameUIActived();
}

void BlackMesaUIInstance::onGameUIHidden()
{
	m_nRepeatKey = Qt::Key_unknown;
	m_pKeyRepeatTimer->stop();
	m_pPublicEngineClient->updateInterfaceProperties();
	emit m_pPublicEngineClient->gameUIHidden();
#ifdef Q_OS_MAC
	// The menu switches to the empty route without a transition, which destroys the open pages' QML contexts
	// now and their objects only at the next deferred delete. While the menu is hidden nothing else flushes
	// them (requestImageData only runs while it is painted), and the Cocoa run loop keeps delivering Qt events:
	// delete them here, so nothing can reach a page item that has lost its QML context.
	QCoreApplication::sendPostedEvents( 0, QEvent::DeferredDelete );
#endif
#line 164
}

void BlackMesaUIInstance::onKeyCaptured( int code )
{
	emit m_pPublicEngineClient->keyCaptured( (BlackMesaUIEngineClient::KeyCode)code );
}

void BlackMesaUIInstance::onGameConsoleActived()
{
	m_nRepeatKey = Qt::Key_unknown;
	m_pKeyRepeatTimer->stop();
	emit m_pPublicEngineClient->gameConsoleActived();
}

void BlackMesaUIInstance::onGameConsoleHidden()
{
	m_nRepeatKey = Qt::Key_unknown;
	m_pKeyRepeatTimer->stop();
	emit m_pPublicEngineClient->gameConsoleHidden();
}

void BlackMesaUIInstance::onGameConsoleCleared()
{
	emit m_pPublicEngineClient->gameConsoleCleared();
}

void BlackMesaUIInstance::shutdown()
{
	if ( !m_bShuttingDown )
	{
		m_bShuttingDown = true;
		QCoreApplication::postEvent( this, new QEvent( QEvent::Close ) );
		QCoreApplication::processEvents();
		delete this;
	}
}

void BlackMesaUIInstance::performKeyboardAutoRepeatFinisher()
{
	QKeyEvent *pKeyEvent = new QKeyEvent( QEvent::KeyRelease, m_nRepeatKey, m_keyboardModifiers );
	QCoreApplication::postEvent( m_pQuickWindow, pKeyEvent );
	m_pKeyRepeatTimer->setInterval( 40 );
	pKeyEvent = new QKeyEvent( QEvent::KeyPress, m_nRepeatKey, m_keyboardModifiers );
	QCoreApplication::postEvent( m_pQuickWindow, pKeyEvent );
}

void BlackMesaUIInstance::onKeyCodePressed( int code )
{
	if ( Q_UNLIKELY( !m_bInitialized ) )
		return;

	int key = translateSourceEngineKeyCode( code );
	Qt::KeyboardModifier modifier = translateQtKeyToKeyboardModifier( key );
	m_keyboardModifiers |= modifier;
	if ( !modifier )
	{
		m_nRepeatKey = key;
		m_pKeyRepeatTimer->setInterval( 240 );
		m_pKeyRepeatTimer->start();
	}

#if defined( _WIN32 ) && defined( _M_IX86 )
	if ( code < BlackMesaUIEngineClient::JOYSTICK_FIRST )
		emit m_pPublicEngineClient->navigationSourceChanged( 0 );
	else
		emit m_pPublicEngineClient->navigationSourceChanged( 1 );
#else
	if ( code >= BlackMesaUIEngineClient::JOYSTICK_FIRST )
		emit m_pPublicEngineClient->navigationSourceChanged( 1 );
	else
		emit m_pPublicEngineClient->navigationSourceChanged( 0 );
#endif
	m_pPublicEngineClient->updateInputProperties();

	QKeyEvent *pKeyEvent = new QKeyEvent( QEvent::KeyPress, key, m_keyboardModifiers );
	QCoreApplication::postEvent( m_pQuickWindow, pKeyEvent );
}

void BlackMesaUIInstance::onKeyCodeReleased( int code )
{
	if ( Q_UNLIKELY( !m_bInitialized ) )
		return;

	int key = translateSourceEngineKeyCode( code );
	Qt::KeyboardModifier modifier = translateQtKeyToKeyboardModifier( key );
	m_keyboardModifiers &= ~modifier;
#if defined( _WIN32 ) && defined( _M_IX86 )
	if ( !modifier && m_nRepeatKey == key )
#else
	if ( !modifier && key == m_nRepeatKey )
#endif
	{
		m_nRepeatKey = Qt::Key_unknown;
		m_pKeyRepeatTimer->stop();
	}

	QKeyEvent *pKeyEvent = new QKeyEvent( QEvent::KeyRelease, key, m_keyboardModifiers );
	QCoreApplication::postEvent( m_pQuickWindow, pKeyEvent );
}

void BlackMesaUIInstance::releaseHeldKeys()
{
	if ( Q_UNLIKELY( !m_bInitialized ) )
		return;

	if ( m_nRepeatKey == Qt::Key_unknown )
		return;

	m_pKeyRepeatTimer->stop();
	QKeyEvent *pKeyEvent = new QKeyEvent( QEvent::KeyRelease, m_nRepeatKey, m_keyboardModifiers );
	QCoreApplication::postEvent( m_pQuickWindow, pKeyEvent );
	m_nRepeatKey = Qt::Key_unknown;
}

void BlackMesaUIInstance::onKeyTyped( wchar_t unichar )
{
	if ( Q_UNLIKELY( !m_bInitialized ) )
		return;

#if defined( _WIN32 ) && defined( _M_IX86 )
	QKeyEvent *pKeyEvent = new QKeyEvent( QEvent::KeyPress, Qt::Key_unknown, m_keyboardModifiers, QString( static_cast<ushort>( unichar ) ) );
	QCoreApplication::postEvent( m_pQuickWindow, pKeyEvent );
	pKeyEvent = new QKeyEvent( QEvent::KeyRelease, Qt::Key_unknown, m_keyboardModifiers, QString( static_cast<ushort>( unichar ) ) );
	QCoreApplication::postEvent( m_pQuickWindow, pKeyEvent );
#else
	QKeyEvent *pKeyEvent = new QKeyEvent( QEvent::KeyPress, Qt::Key_unknown, m_keyboardModifiers, QString( QChar( unichar ) ) );
	QCoreApplication::postEvent( m_pQuickWindow, pKeyEvent );
	pKeyEvent = new QKeyEvent( QEvent::KeyRelease, Qt::Key_unknown, m_keyboardModifiers, QString( QChar( unichar ) ) );
	QCoreApplication::postEvent( m_pQuickWindow, pKeyEvent );
#endif
}

void BlackMesaUIInstance::onLevelLoadingStarted( const char *levelName, bool bLocalServer, bool bShowProgressDialog )
{
	m_nRepeatKey = Qt::Key_unknown;
	m_pKeyRepeatTimer->stop();
	m_pPublicEngineClient->updateSessionProperties();
	m_pPublicEngineClient->updateInterfaceProperties();
#ifdef Q_OS_MAC
	// Map loads dump thousands of console lines into the QML log model.
	m_pPublicEngineClient->clearConsoleMessages();
#endif
	emit m_pPublicEngineClient->levelLoadingStarted( QString( levelName ), bLocalServer, bShowProgressDialog );
}

void BlackMesaUIInstance::onLevelLoadingFinished( bool bError, const char *failureReason, const char *extendedReason )
{
	m_nRepeatKey = Qt::Key_unknown;
	m_pKeyRepeatTimer->stop();
	m_pPublicEngineClient->updateSessionProperties();
	m_pPublicEngineClient->updateInterfaceProperties();
	emit m_pPublicEngineClient->levelLoadingFinished( bError, QString( failureReason ), QString( extendedReason ) );
#ifdef Q_OS_MAC
	m_pPublicEngineClient->clearConsoleMessages();
	if ( m_pQmlEngine )
	{
		m_pQmlEngine->trimComponentCache();
		m_pQmlEngine->collectGarbage();
	}
	QPixmapCache::clear();
	QCoreApplication::sendPostedEvents( 0, QEvent::DeferredDelete );
	int nChildren = m_pRootItem ? m_pRootItem->findChildren<QObject *>().count() : 0;
	qInfo() << "BlackMesaUI after map qml_children" << nChildren;
#endif
}

void BlackMesaUIInstance::onUpdateProgressValue( float progress, const char *statusText )
{
	m_pPublicEngineClient->updateInterfaceProperties();
	emit m_pPublicEngineClient->updateProgressValue( progress, QString( statusText ) );
}

void BlackMesaUIInstance::onGameConsoleMessage( const char *pszMessage )
{
	m_pPublicEngineClient->printConsoleMessage( QColor( Qt::lightGray ), QString::fromUtf8( pszMessage ) );
}

void BlackMesaUIInstance::onGameConsoleDeveloperMessage( const char *pszMessage )
{
	m_pPublicEngineClient->printConsoleMessage( QColor( Qt::lightGray ), QString::fromUtf8( pszMessage ) );
}

void BlackMesaUIInstance::onGameConsoleColoredMessage( const ProxyUIVector3D &color, float alpha, const char *pszMessage )
{
	QColor messageColor = QColor::fromRgbF( color.x, color.y, color.z, alpha );
	m_pPublicEngineClient->printConsoleMessage( messageColor, QString::fromUtf8( pszMessage ) );
}

void BlackMesaUIInstance::onMatchmakingQueryCompleted( void *pQuery )
{
	emit m_pPublicEngineClient->matchmakingQueryCompleted( QString::number( reinterpret_cast<quintptr>( pQuery ), 16 ).toUpper() );
}

BlackMesaUIInstance::BlackMesaUIInstance()
	: m_pRenderer( nullptr ),
	m_pRenderThread( nullptr ),
	m_pEngineContext( nullptr ),
	m_pContext( nullptr ),
	m_pOffscreenSurface( nullptr ),
	m_pRenderControl( nullptr ),
	m_pQuickWindow( nullptr ),
	m_pQmlEngine( nullptr ),
	m_pQmlComponent( nullptr ),
	m_pRootItem( nullptr ),
	m_pFrameTimer( nullptr ),
	m_pEngineClient( nullptr ),
	m_pPublicEngineClient( nullptr ),
	m_pImageProvider( nullptr ),
	m_pNetworkAccessManagerFactory( nullptr ),
	m_bInitialized( false ),
	m_bRendererInitialized( false ),
	m_bUpdateRequested( false ),
	m_bShuttingDown( false ),
	m_mouseButtons( Qt::NoButton ),
	m_keyboardModifiers( Qt::NoModifier ),
	m_pKeyRepeatTimer( nullptr ),
	m_nRepeatKey( Qt::Key_unknown )
{
	s_lastCreatedInstanceReference = this;
}

void BlackMesaUIInstance::polishSyncAndRender()
{
#ifdef Q_OS_MAC
	// polishItems() starts with Qt's synthetic hover (QQuickWindowPrivate::flushFrameSynchronousEvents), which runs
	// QML hover handlers like a mouse move does (BlackMesaUIInputGate).
	QCoreApplication::sendPostedEvents( 0, QEvent::DeferredDelete );
#endif
#line 387
	m_pRenderControl->polishItems();

	QMutexLocker lock( m_pRenderer->mutex() );
	m_pRenderer->requestRender();
	m_pRenderer->cond()->wait( m_pRenderer->mutex() );
	m_bUpdateRequested = false;
}

void BlackMesaUIInstance::updateWindowGeometry()
{
#if defined( _WIN32 ) && defined( _M_IX86 )
	m_pRootItem->setSize( QSizeF( m_pRenderer->m_width, m_pRenderer->m_height ) );
	m_pQuickWindow->setGeometry( 0, 0, uiRoundUpPowerOfTwo( m_pRenderer->m_width ), uiRoundUpPowerOfTwo( m_pRenderer->m_height ) );
#else
	m_pRootItem->setSize( QSizeF( m_pRenderer->width(), m_pRenderer->height() ) );
	m_pQuickWindow->setGeometry( 0, 0, uiRoundUpPowerOfTwo( m_pRenderer->width() ), uiRoundUpPowerOfTwo( m_pRenderer->height() ) );
#endif
}

#ifdef __LP64__
// Mirrors GLMTexSharedHandle_t (public/togl/linuxwin/cglmtex.h); tometal sets nReserved 'MTL1' (IOSurface, rectangle texture).
struct SharedTextureLayout_t
{
	void *pContext;
	void *pDisplay;
	unsigned long window;
	unsigned int nReserved;
	GLuint texName;
};
#endif

void BlackMesaUIInstance::setShareableTextureHandle( ShareableTextureHandle_t handle, int width, int height )
{
	QMutexLocker lock( m_pRenderer->mutex() );
#if defined( _WIN32 ) && defined( _M_IX86 )
	m_pRenderer->m_externalTexture = handle;
	m_pRenderer->m_width = width;
	m_pRenderer->m_height = height;
#elif defined( Q_OS_WIN )
	// D3D supplies the share handle itself, not a pointer to a GL texture description.
	m_pRenderer->setExternalTexture( handle, width, height );
#elif defined( Q_OS_MAC ) && defined( __LP64__ )
	const auto *shared = reinterpret_cast<const SharedTextureLayout_t *>( handle );
	m_pRenderer->setExternalTexture( shared ? shared->texName | ( shared->nReserved == 0x4d544c31u ? 0x80000000u : 0u ) : 0, width, height );
#elif defined( __LP64__ )
	m_pRenderer->setExternalTexture( handle ? reinterpret_cast<const SharedTextureLayout_t *>( handle )->texName : 0, width, height );
#else
	m_pRenderer->setExternalTexture( reinterpret_cast<const GLuint *>( handle )[4], width, height );
#endif
	if ( m_bInitialized )
		updateWindowGeometry();
}

void BlackMesaUIInstance::createQmlEngine()
{
	m_pQmlEngine = new QQmlEngine( this );
	m_pQmlEngine->setNetworkAccessManagerFactory( m_pNetworkAccessManagerFactory );
	if ( !m_pQmlEngine->incubationController() )
		m_pQmlEngine->setIncubationController( m_pQuickWindow->incubationController() );

#if defined( _WIN32 ) && defined( _M_IX86 )
	m_pImageProvider = new BlackMesaQuickImageProvider( QQmlImageProviderBase::Image, QQmlImageProviderBase::Flags() );
#else
	m_pImageProvider = new BlackMesaQuickImageProvider( QQmlImageProviderBase::Image );
#endif
	m_pImageProvider->setParentInstance( this );
	m_pQmlEngine->addImageProvider( "game", m_pImageProvider );
}

void BlackMesaUIInstance::destroyQmlEngine()
{
	m_bInitialized = false;
	m_bUpdateRequested = false;

	delete m_pRootItem;
	m_pRootItem = nullptr;
	delete m_pQmlComponent;
	m_pQmlComponent = nullptr;
	delete m_pQmlEngine;
	m_pQmlEngine = nullptr;
	m_pImageProvider = nullptr;
}

BlackMesaUIInstance::~BlackMesaUIInstance()
{
	if ( s_lastCreatedInstanceReference == this )
		s_lastCreatedInstanceReference = nullptr;

	m_pRenderer->mutex()->lock();
	m_pRenderer->requestCleanup();
	m_pRenderer->cond()->wait( m_pRenderer->mutex() );
	m_pRenderer->mutex()->unlock();

	m_pRenderThread->quit();
	m_pRenderThread->wait();
	delete m_pRenderThread;
	m_pRenderThread = nullptr;
	m_pRenderer = nullptr;

	destroyQmlEngine();

	delete m_pKeyRepeatTimer;
	m_pKeyRepeatTimer = nullptr;
	delete m_pFrameTimer;
	m_pFrameTimer = nullptr;

	bool bCurrent = m_pContext->makeCurrent( m_pOffscreenSurface );
	delete m_pRenderControl;
	m_pRenderControl = nullptr;
	delete m_pQuickWindow;
	m_pQuickWindow = nullptr;
	if ( bCurrent )
		m_pContext->doneCurrent();

	delete m_pNetworkAccessManagerFactory;
	m_pNetworkAccessManagerFactory = nullptr;
	delete m_pOffscreenSurface;
	m_pOffscreenSurface = nullptr;
	delete m_pContext;
	m_pContext = nullptr;
	delete m_pPublicEngineClient;
	m_pPublicEngineClient = nullptr;
}

IProxyUIEngineClient *BlackMesaUIInstance::engineUIClient() const
{
	return m_pEngineClient;
}

BlackMesaUIEngineClient *BlackMesaUIInstance::publicEngineUIClient() const
{
	return m_pPublicEngineClient;
}

static QObject *BlackMesaEngineSingletonTypeProvider( QQmlEngine *pEngine, QJSEngine *pScriptEngine )
{
	Q_UNUSED( pScriptEngine );

	BlackMesaUIInstance *pInstance = static_cast<BlackMesaUIInstance *>( pEngine->parent() );
#if defined( _WIN32 ) && defined( _M_IX86 )
	if ( pInstance )
	{
		BlackMesaUIEngineClient *pEngineClient = pInstance->publicEngineUIClient();
		QQmlEngine::setObjectOwnership( pEngineClient, QQmlEngine::CppOwnership );
		return pEngineClient;
	}
	return nullptr;
#else
	if ( !pInstance )
		return nullptr;

	BlackMesaUIEngineClient *pEngineClient = pInstance->publicEngineUIClient();
	QQmlEngine::setObjectOwnership( pEngineClient, QQmlEngine::CppOwnership );
	return pEngineClient;
#endif
}

BlackMesaUIInstance *BlackMesaUIInstance::lastCreatedInstance()
{
	return s_lastCreatedInstanceReference;
}

void BlackMesaUIInstance::startInstance()
{
	qInfo() << "Loading Black Mesa UI instance...";

	disconnect( m_pQmlComponent, &QQmlComponent::statusChanged, this, &BlackMesaUIInstance::startInstance );

	if ( m_pQmlComponent->isError() )
	{
		const QList<QQmlError> errorList = m_pQmlComponent->errors();
		for ( const QQmlError &error : errorList )
			qWarning() << error.url() << error.line() << error;
		return;
	}

	// Creating the root object can switch the current GL context away from the engine's
#ifdef Q_OS_MAC
	void *pSavedCGL = BlackMesaUI_CurrentCGL();
	QObject *pRootObject = m_pQmlComponent->create();
	BlackMesaUI_MakeCurrentCGL( pSavedCGL );
#elif defined( Q_OS_WIN )
	QObject *pRootObject = m_pQmlComponent->create();
#else
	Display *pDisplay = glXGetCurrentDisplay();
	GLXDrawable drawable = glXGetCurrentDrawable();
	GLXContext context = glXGetCurrentContext();
	QObject *pRootObject = m_pQmlComponent->create();
	glXMakeCurrent( pDisplay, drawable, context );
#endif

	if ( m_pQmlComponent->isError() )
	{
		const QList<QQmlError> errorList = m_pQmlComponent->errors();
		for ( const QQmlError &error : errorList )
			qWarning() << error.url() << error.line() << error;
		delete pRootObject;
		return;
	}

	m_pRootItem = qobject_cast<QQuickItem *>( pRootObject );
	if ( !m_pRootItem )
	{
		qWarning() << "Root Item Is Not an QQuickItem";
		delete pRootObject;
		return;
	}

	m_pRootItem->setParentItem( m_pQuickWindow->contentItem() );
	updateWindowGeometry();
#ifdef Q_OS_MAC
	qInfo() << "BlackMesaUI QML root ready qml_children" << m_pRootItem->findChildren<QObject *>().count();
#endif

	if ( !m_bRendererInitialized )
	{
		m_pRenderer->requestInitialization( m_pEngineClient );
		m_bRendererInitialized = true;
	}

	m_bInitialized = true;
	m_pFrameTimer->start();
	polishSyncAndRender();
}

void BlackMesaUIInstance::onMessageReceived( const char *pszMessage )
{
	QJsonParseError parseError;
	QJsonDocument document = QJsonDocument::fromJson( QByteArray( pszMessage ), &parseError );
	if ( !document.isObject() )
	{
		qWarning( "Message from the game is not a JSON object (%s): %s", qPrintable( parseError.errorString() ), pszMessage );
		return;
	}

	m_pPublicEngineClient->updateSessionProperties();
	m_pPublicEngineClient->updateInterfaceProperties();
	emit m_pPublicEngineClient->messageReceived( document.object().toVariantMap() );
}

bool BlackMesaUIInstance::constructInstance( int argc, const char **argv )
{
#ifdef Q_OS_MAC
	QElapsedTimer uiStartup;
	uiStartup.start();
#endif
	if ( !QCoreApplication::instance() )
	{
		initializeSourceEngineKeyCodesMapping();

		for ( int i = 0; i < argc; i++ )
		{
			if ( !qstricmp( argv[i], "-verbose" ) || !qstricmp( argv[i], "-developer" ) || !qstricmp( argv[i], "-dev" ) )
			{
				qInstallMessageHandler( uiMessageHandler );
				break;
			}
		}

		qmlRegisterSingletonType<BlackMesaUIEngineClient>( "CrowbarCollective", 1, 0, "BlackMesaEngine", BlackMesaEngineSingletonTypeProvider );
#ifdef Q_OS_MAC
		qmlRegisterSingletonType<BlackMesaUIMacDisplays>( "CrowbarCollective", 1, 0, "MacDisplays",
			[]( QQmlEngine *, QJSEngine * ) -> QObject * { return new BlackMesaUIMacDisplays; } );
#endif

#ifdef Q_OS_MAC
		// The engine owns the AppKit delegate and menus. Qt renders QML offscreen.
		QCoreApplication::setAttribute( Qt::AA_PluginApplication );
#endif
#ifdef Q_OS_WIN
		QCoreApplication::setAttribute( Qt::AA_UseOpenGLES );
#else
		QCoreApplication::setAttribute( Qt::AA_UseDesktopOpenGL );
#endif
		s_qtArgStorage.clear();
		s_qtArgv.clear();
		s_qtArgStorage.reserve( argc > 0 ? argc : 1 );
		s_qtArgv.reserve( ( argc > 0 ? argc : 0 ) + 1 );
		for ( int i = 0; i < argc; ++i )
		{
			s_qtArgStorage.append( QByteArray( argv && argv[i] ? argv[i] : "" ) );
		}
		for ( int i = 0; i < s_qtArgStorage.size(); ++i )
		{
			s_qtArgv.append( s_qtArgStorage[i].data() );
		}
		s_qtArgv.append( nullptr );
		s_qtArgc = s_qtArgStorage.size();
		s_guiApplicationReference = new QGuiApplication( s_qtArgc, s_qtArgv.data() );
		setlocale( LC_NUMERIC, "C" );
#if defined( Q_OS_WIN ) && !defined( _WIN64 )
		QWindowsWindowFunctions::setWindowActivationBehavior( QWindowsWindowFunctions::AlwaysActivateWindow );
#endif
		QQuickWindow::setDefaultAlphaBuffer( true );
	}

#ifdef Q_OS_MAC
	void *pSavedCGL = BlackMesaUI_CurrentCGL();
	m_pEngineContext = new QOpenGLContext( this );
	m_pEngineContext->setNativeHandle( BlackMesaUI_CocoaHandleFromCurrentCGL() );
	m_pEngineContext->create();
	BlackMesaUI_MakeCurrentCGL( pSavedCGL );
#elif !defined( Q_OS_WIN )
	Display *pDisplay = glXGetCurrentDisplay();
	GLXDrawable drawable = glXGetCurrentDrawable();
	GLXContext context = glXGetCurrentContext();

	m_pEngineContext = new QOpenGLContext( this );
	m_pEngineContext->setNativeHandle( QVariant::fromValue( QGLXNativeContext( context, pDisplay ) ) );
	m_pEngineContext->create();
	glXMakeCurrent( pDisplay, drawable, context );
#endif

	QSurfaceFormat format;
	format.setDepthBufferSize( 24 );
	format.setStencilBufferSize( 8 );
	format.setRedBufferSize( 8 );
	format.setGreenBufferSize( 8 );
	format.setBlueBufferSize( 8 );
	format.setAlphaBufferSize( 8 );
	format.setSamples( 0 );
	format.setSwapBehavior( QSurfaceFormat::DoubleBuffer );
	format.setSwapInterval( 0 );
#ifdef Q_OS_WIN
	format.setRenderableType( QSurfaceFormat::OpenGLES );
#else
	format.setRenderableType( QSurfaceFormat::OpenGL );
	format.setMajorVersion( 2 );
	format.setMinorVersion( 1 );
#endif

	m_pContext = new QOpenGLContext;
	m_pContext->setFormat( format );
	m_pContext->setShareContext( m_pEngineContext );
	m_pContext->create();

	m_pOffscreenSurface = new QOffscreenSurface;
	m_pOffscreenSurface->setFormat( m_pContext->format() );
	m_pOffscreenSurface->create();

	m_pRenderControl = new QQuickRenderControl( this );

	m_pQuickWindow = new QQuickWindow( m_pRenderControl );
	m_pQuickWindow->setClearBeforeRendering( true );
	m_pQuickWindow->setColor( QColor( Qt::transparent ) );
#ifdef Q_OS_MAC
	m_pQuickWindow->installEventFilter( new BlackMesaUIInputGate( this ) );
#endif
#line 653
	QCoreApplication::postEvent( m_pQuickWindow, new QFocusEvent( QEvent::FocusIn, Qt::ActiveWindowFocusReason ) );
	QCoreApplication::processEvents();

#if defined( _WIN32 ) && defined( _M_IX86 )
	m_pRenderer = new BlackMesaUIRenderer();
	m_pRenderer->m_context = m_pContext;
	m_pRenderer->m_surface = m_pOffscreenSurface;
	m_pRenderer->m_quickWindow = m_pQuickWindow;
	m_pRenderer->m_renderControl = m_pRenderControl;
#else
	BlackMesaUIRenderer *pRenderer = new BlackMesaUIRenderer();
	m_pRenderer = pRenderer;
	pRenderer->setContext( m_pContext );
	pRenderer->setSurface( m_pOffscreenSurface );
	pRenderer->setQuickWindow( m_pQuickWindow );
	pRenderer->setRenderControl( m_pRenderControl );
#endif

	m_pRenderThread = new QThread;
	connect( m_pRenderThread, &QThread::finished, m_pRenderer, &QObject::deleteLater );

	m_pRenderControl->prepareThread( m_pRenderThread );
	m_pContext->moveToThread( m_pRenderThread );
	m_pRenderer->moveToThread( m_pRenderThread );

	m_pFrameTimer = new QElapsedTimer;

	m_pKeyRepeatTimer = new QTimer;
	m_pKeyRepeatTimer->setSingleShot( false );
	connect( m_pKeyRepeatTimer, &QTimer::timeout, this, &BlackMesaUIInstance::performKeyboardAutoRepeatFinisher );

	m_pRenderThread->start();

	connect( m_pRenderControl, &QQuickRenderControl::renderRequested, this, &BlackMesaUIInstance::requestUpdate );
	connect( m_pRenderControl, &QQuickRenderControl::sceneChanged, this, &BlackMesaUIInstance::requestUpdate );

#ifdef Q_OS_MAC
	qInfo() << "BlackMesaUI GL+offscreen" << uiStartup.elapsed() << "ms";
#endif
	return true;
}

void BlackMesaUIInstance::startQuickScene( const QString &fileName )
{
	m_sceneFileName = fileName;
	m_pQmlComponent = new QQmlComponent( m_pQmlEngine, QUrl( m_sceneFileName ) );
	if ( m_pQmlComponent->isLoading() )
		connect( m_pQmlComponent, &QQmlComponent::statusChanged, this, &BlackMesaUIInstance::startInstance );
	else
		startInstance();
}

void BlackMesaUIInstance::initialize( IProxyUIEngineClient *pEngineClient, int argc, const char **argv )
{
	constructInstance( argc, argv );

	m_pEngineClient = pEngineClient;
	m_pNetworkAccessManagerFactory = new BlackMesaUINetworkAccessManagerFactory( this );
	m_pPublicEngineClient = new BlackMesaUIEngineClient( m_pEngineClient, nullptr );

	createQmlEngine();
	startQuickScene( QStringLiteral( "vfs:///ui/main.qml" ) );
	QCoreApplication::processEvents();
}

void BlackMesaUIInstance::reload()
{
	if ( !m_bShuttingDown && m_pQmlEngine && !m_sceneFileName.isEmpty() )
	{
		m_pKeyRepeatTimer->stop();
		m_nRepeatKey = Qt::Key_unknown;
		m_mouseButtons = Qt::NoButton;
		m_keyboardModifiers = Qt::NoModifier;

		destroyQmlEngine();
		createQmlEngine();
		startQuickScene( m_sceneFileName );
		QCoreApplication::processEvents();
	}
}

void BlackMesaUIInstance::onMatchmakingServerResponded( const ProxyUIServerEntry &server, void *pQuery )
{
	QVariantMap serverEntry;
	serverEntry["name"] = QString::fromUtf8( server.name );
	serverEntry["map"] = QString::fromUtf8( server.map );
	serverEntry["gameDirectory"] = QString::fromUtf8( server.gameDirectory );
	serverEntry["gameDescription"] = QString::fromUtf8( server.gameDescription );
	serverEntry["connectionAddressString"] = QString::fromUtf8( server.connectionAddressString );
	serverEntry["steamApplicationId"] = server.steamApplicationId;
	serverEntry["ping"] = server.ping;
	serverEntry["playersOnServerCurrently"] = server.playersOnServerCurrently;
	serverEntry["playersOnServerMaximum"] = server.playersOnServerMaximum;
	serverEntry["botsOnServerCurrently"] = server.botsOnServerCurrently;
	serverEntry["isPasswordProtected"] = server.isPasswordProtected;
	serverEntry["isSecure"] = server.isSecure;
	serverEntry["lastPlayed"] = QDateTime::fromSecsSinceEpoch( server.lastPlayed );
	serverEntry["lastPlayedTimestamp"] = server.lastPlayed;
	serverEntry["queryPort"] = server.queryPort;
	serverEntry["isResponding"] = server.isResponding;

	emit m_pPublicEngineClient->matchmakingServerResponded( serverEntry, QString::number( reinterpret_cast<quintptr>( pQuery ), 16 ).toUpper() );
}

bool BlackMesaUIInstance::event( QEvent *pEvent )
{
	if ( pEvent->type() == UPDATE )
	{
		// Render at most 90 frames a second
		if ( !m_bShuttingDown && m_bInitialized )
		{
			if ( m_pFrameTimer->nsecsElapsed() >= 1000000000 / 90 )
			{
				m_pFrameTimer->start();
				polishSyncAndRender();
				return true;
			}
		}

		m_bUpdateRequested = false;
		return true;
	}
	else if ( pEvent->type() == QEvent::Close )
	{
		m_pRenderer->aboutToQuit();
		return true;
	}

	return QObject::event( pEvent );
}
