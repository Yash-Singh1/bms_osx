//========= Copyright Crowbar Collective, All rights reserved. ============//
//
// Purpose: Render thread side of the UI instance
//
//===========================================================================//

#if defined( _WIN32 ) && defined( _M_IX86 )
// MSVC emits Qt imports in declaration order. Include these before the project headers.
#include <QGuiApplication>
#include <QDebug>
#include <QThread>
#include <QQuickRenderControl>
#include <QtMath>
#endif

#include "BlackMesaUIRenderer.h"
#include "BlackMesaUI.h"
#include "IProxyUIEngineClient.h"

#include <QCoreApplication>
#include <QThread>
#include <QDateTime>
#include <QDebug>
#include <QVector2D>
#include <QOpenGLContext>
#include <QOpenGLFunctions>
#include <QOpenGLShaderProgram>
#include <QOffscreenSurface>
#include <QQuickWindow>
#include <QQuickRenderControl>
#include <math.h>
#ifdef Q_OS_WIN
#include <QGuiApplication>
#include <qpa/qplatformnativeinterface.h>
#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <intrin.h>
#endif

static const QEvent::Type INITIALIZE = QEvent::Type( QEvent::User + 1 );
static const QEvent::Type RENDER = QEvent::Type( QEvent::User + 2 );
static const QEvent::Type CLEANUP = QEvent::Type( QEvent::User + 3 );

static const unsigned int SHAREABLE_TEXTURE_LOCK_UI = 0x21d;

static const GLfloat g_attributeUVArray[] =
{
	0.0f, 0.0f,
	0.0f, 1.0f,
	1.0f, 0.0f,
	0.0f, 1.0f,
	1.0f, 0.0f,
	1.0f, 1.0f,
};

static const GLfloat g_attributePositionArray[] =
{
	-1.0f, -1.0f,
	-1.0f, 1.0f,
	1.0f, -1.0f,
	-1.0f, 1.0f,
	1.0f, -1.0f,
	1.0f, 1.0f,
};

void BlackMesaUIRenderer::requestInitialization( IProxyUIEngineClient *pEngineClient )
{
	m_pEngineClient = pEngineClient;
	QCoreApplication::postEvent( this, new QEvent( INITIALIZE ) );
}

void BlackMesaUIRenderer::requestRender()
{
	QCoreApplication::postEvent( this, new QEvent( RENDER ) );
}

void BlackMesaUIRenderer::requestCleanup()
{
	QCoreApplication::postEvent( this, new QEvent( CLEANUP ) );
}

void BlackMesaUIRenderer::initialize()
{
	m_context->makeCurrent( m_surface );
	m_renderControl->initialize( m_context );
}

#if defined( Q_OS_WIN ) && !defined( _WIN64 )
Q_ALWAYS_INLINE void BlackMesaUIRenderer::releaseExternalFramebuffer( QOpenGLFunctions *f )
{
	if ( m_externalFramebuffer )
	{
		f->glBindFramebuffer( GL_FRAMEBUFFER, 0 );
		f->glBindRenderbuffer( GL_RENDERBUFFER, 0 );
		f->glBindTexture( GL_TEXTURE_2D, m_sharedTexture );
		eglReleaseTexImage( m_eglDisplay, m_eglSurface, EGL_BACK_BUFFER );
		f->glBindTexture( GL_TEXTURE_2D, 0 );
		f->glDeleteTextures( 1, &m_sharedTexture );
		eglDestroySurface( m_eglDisplay, m_eglSurface );
		f->glDeleteRenderbuffers( 1, &m_externalRenderbuffer );
		f->glDeleteFramebuffers( 1, &m_externalFramebuffer );
		m_eglSurface = nullptr;
		m_sharedTexture = 0;
		m_externalRenderbuffer = 0;
		m_externalFramebuffer = 0;
	}
}
#endif

void BlackMesaUIRenderer::cleanup()
{
	if ( !m_context->makeCurrent( m_surface ) )
	{
		qWarning() << "Failed To Make Context Current During Cleanup";
		m_cond.wakeOne();
		return;
	}

	QOpenGLFunctions *f = m_context->functions();

	m_renderControl->invalidate();

	if ( m_internalFramebuffer )
	{
		f->glBindFramebuffer( GL_FRAMEBUFFER, 0 );
		f->glBindRenderbuffer( GL_RENDERBUFFER, 0 );
		f->glBindTexture( GL_TEXTURE_2D, 0 );
		f->glDeleteTextures( 1, &m_internalTexture );
		f->glDeleteRenderbuffers( 1, &m_internalRenderbuffer );
		f->glDeleteFramebuffers( 1, &m_internalFramebuffer );
		m_internalTexture = 0;
		m_internalRenderbuffer = 0;
		m_internalFramebuffer = 0;
	}

#if defined( Q_OS_WIN ) && !defined( _WIN64 )
	releaseExternalFramebuffer( f );
#else
	if ( m_externalFramebuffer )
	{
		f->glBindFramebuffer( GL_FRAMEBUFFER, 0 );
		f->glBindRenderbuffer( GL_RENDERBUFFER, 0 );
		f->glDeleteRenderbuffers( 1, &m_externalRenderbuffer );
		f->glDeleteFramebuffers( 1, &m_externalFramebuffer );
		m_externalRenderbuffer = 0;
		m_externalFramebuffer = 0;
	}
#endif

#if defined( Q_OS_WIN ) && defined( _WIN64 )
	releaseSharedSurface();
#endif
	m_context->doneCurrent();
	m_context->moveToThread( QCoreApplication::instance()->thread() );

	m_cond.wakeOne();
}

bool BlackMesaUIRenderer::ensureInternalFramebufferObject()
{
	QOpenGLFunctions *f = m_context->functions();

#if defined( _WIN32 ) && defined( _M_IX86 )
	bool unchanged = true;
	if ( m_width != m_internalWidth || m_height != m_internalHeight )
	{
#else
	if ( m_width == m_internalWidth && m_height == m_internalHeight )
		return true;
#endif

		if ( m_internalFramebuffer )
		{
			f->glBindFramebuffer( GL_FRAMEBUFFER, 0 );
			f->glBindRenderbuffer( GL_RENDERBUFFER, 0 );
			f->glBindTexture( GL_TEXTURE_2D, 0 );
			f->glDeleteTextures( 1, &m_internalTexture );
			f->glDeleteRenderbuffers( 1, &m_internalRenderbuffer );
			f->glDeleteFramebuffers( 1, &m_internalFramebuffer );
			m_internalTexture = 0;
			m_internalRenderbuffer = 0;
			m_internalFramebuffer = 0;
		}

		f->glGenTextures( 1, &m_internalTexture );
		f->glGenRenderbuffers( 1, &m_internalRenderbuffer );
		f->glGenFramebuffers( 1, &m_internalFramebuffer );

		f->glBindTexture( GL_TEXTURE_2D, m_internalTexture );
		f->glTexParameteri( GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT );
		f->glTexParameteri( GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT );
		f->glTexParameteri( GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST );
		f->glTexParameteri( GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST );
#ifdef Q_OS_WIN
		// ANGLE uses the GLES 2.0 unsized internal format.
		const GLint format = GL_RGBA;
#else
		const GLint format = GL_RGBA8;
#endif
		f->glTexImage2D( GL_TEXTURE_2D, 0, format, uiRoundUpPowerOfTwo( m_width ), uiRoundUpPowerOfTwo( m_height ), 0, GL_RGBA, GL_UNSIGNED_BYTE, 0 );
		f->glBindTexture( GL_TEXTURE_2D, 0 );

		f->glBindRenderbuffer( GL_RENDERBUFFER, m_internalRenderbuffer );
		f->glRenderbufferStorage( GL_RENDERBUFFER, GL_DEPTH24_STENCIL8, uiRoundUpPowerOfTwo( m_width ), uiRoundUpPowerOfTwo( m_height ) );
		f->glBindRenderbuffer( GL_RENDERBUFFER, 0 );

		f->glBindFramebuffer( GL_FRAMEBUFFER, m_internalFramebuffer );
		f->glFramebufferTexture2D( GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, m_internalTexture, 0 );
		f->glFramebufferRenderbuffer( GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, m_internalRenderbuffer );
		f->glFramebufferRenderbuffer( GL_FRAMEBUFFER, GL_STENCIL_ATTACHMENT, GL_RENDERBUFFER, m_internalRenderbuffer );
		f->glClear( GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT | GL_STENCIL_BUFFER_BIT );
		f->glBindFramebuffer( GL_FRAMEBUFFER, 0 );

		m_quickWindow->setRenderTarget( m_internalFramebuffer, QSize( uiRoundUpPowerOfTwo( m_width ), uiRoundUpPowerOfTwo( m_height ) ) );

		m_internalWidth = m_width;
		m_internalHeight = m_height;
#if defined( _WIN32 ) && defined( _M_IX86 )
		unchanged = false;
	}
	return unchanged;
#else
	return false;
#endif
}

#if defined( Q_OS_WIN ) && defined( _WIN64 )
void BlackMesaUIRenderer::releaseSharedSurface()
{
	if ( m_eglSurface )
	{
		eglReleaseTexImage( m_eglDisplay, m_eglSurface, EGL_BACK_BUFFER );
		eglDestroySurface( m_eglDisplay, m_eglSurface );
		m_eglSurface = nullptr;
	}
	if ( m_sharedTexture )
	{
		m_context->functions()->glDeleteTextures( 1, &m_sharedTexture );
		m_sharedTexture = 0;
	}
	m_lastExternalTexture = 0;
}
#endif

#if defined( _WIN32 ) && defined( _M_IX86 )
static void logEglString( EGLDisplay display, EGLint name, const char *format )
{
	qDebug() << qPrintable( QString( format ).arg( eglQueryString( display, name ) ) );
}
#endif

bool BlackMesaUIRenderer::ensureExternalFramebufferObject()
{
	QOpenGLFunctions *f = m_context->functions();

	if ( m_externalTexture == m_lastExternalTexture )
		return true;

#if defined( Q_OS_WIN ) && !defined( _WIN64 )
	releaseExternalFramebuffer( f );
#else
	if ( m_externalFramebuffer )
	{
		f->glBindFramebuffer( GL_FRAMEBUFFER, 0 );
		f->glBindRenderbuffer( GL_RENDERBUFFER, 0 );
		f->glDeleteRenderbuffers( 1, &m_externalRenderbuffer );
		f->glDeleteFramebuffers( 1, &m_externalFramebuffer );
		m_externalRenderbuffer = 0;
		m_externalFramebuffer = 0;
	}
#endif

#ifdef Q_OS_WIN
#ifdef _WIN64
	releaseSharedSurface();
	if ( !m_externalTexture )
		return false;
	QPlatformNativeInterface *native = QGuiApplication::platformNativeInterface();
	if ( !native )
		return false;
	m_eglDisplay = native->nativeResourceForContext( "eglDisplay", m_context );
	EGLConfig config = native->nativeResourceForContext( "eglConfig", m_context );
#else
	// A failed import must not suppress the next attempt with the same handle.
	m_lastExternalTexture = 0;
	if ( !m_externalTexture )
		return false;
	EGLConfig config = m_eglConfig;
#endif
	if ( !config || !m_eglDisplay )
		return false;
#ifndef _WIN64
#if defined( _WIN32 ) && defined( _M_IX86 )
	logEglString( m_eglDisplay, EGL_VENDOR, "EGL Vendor: %1" );
	logEglString( m_eglDisplay, EGL_VERSION, "EGL Version: %1" );
	logEglString( m_eglDisplay, EGL_EXTENSIONS, "EGL Extensions: %1" );
	qDebug() << qPrintable( QString( "m_eglClientBuffer = 0x%1, m_renderTargetWidth = %2, m_renderTargetHeight = %3" )
		.arg( m_externalTexture, 0, 16 ).arg( m_width ).arg( m_height ) );
#else
	qDebug() << qPrintable( QString( "EGL vendor %1" ).arg( eglQueryString( m_eglDisplay, EGL_VENDOR ) ) );
	qDebug() << qPrintable( QString( "EGL version %1" ).arg( eglQueryString( m_eglDisplay, EGL_VERSION ) ) );
	qDebug() << qPrintable( QString( "EGL extensions %1" ).arg( eglQueryString( m_eglDisplay, EGL_EXTENSIONS ) ) );
	qDebug() << qPrintable( QString( "Shared texture handle 0x%1, size %2 x %3" )
		.arg( m_externalTexture, 0, 16 ).arg( m_width ).arg( m_height ) );
#endif
#endif
	const EGLint attributes[] = {
		EGL_WIDTH, uiRoundUpPowerOfTwo( m_width ), EGL_HEIGHT, uiRoundUpPowerOfTwo( m_height ),
		EGL_TEXTURE_FORMAT, EGL_TEXTURE_RGBA, EGL_TEXTURE_TARGET, EGL_TEXTURE_2D, EGL_NONE
	};
	m_eglSurface = eglCreatePbufferFromClientBuffer( m_eglDisplay, EGL_D3D_TEXTURE_2D_SHARE_HANDLE_ANGLE,
		reinterpret_cast<EGLClientBuffer>( m_externalTexture ), config, attributes );
#ifndef _WIN64
	const EGLint error = eglGetError();
#if defined( _M_IX86 )
	qDebug() << qPrintable( QString( "eglErrorValue = 0x%1, m_eglSurface = 0x%2" )
		.arg( error, 0, 16 ).arg( reinterpret_cast<quintptr>( m_eglSurface ), 0, 16 ) );
#else
	qDebug() << qPrintable( QString( "EGL status 0x%1 for surface 0x%2" )
		.arg( error, 0, 16 ).arg( reinterpret_cast<quintptr>( m_eglSurface ), 0, 16 ) );
#endif
#endif
	if ( !m_eglSurface )
	{
#ifdef _WIN64
		qWarning() << "Cannot import shared texture" << eglGetError() << eglQueryString( m_eglDisplay, EGL_VENDOR );
#elif defined( _M_IX86 )
		const char *vendor = eglQueryString( m_eglDisplay, EGL_VENDOR );
		qWarning() << qPrintable( QString( "Cannot import shared texture %1" ).arg( error ) )
			<< ( vendor ? vendor : "" );
#else
		qWarning() << "Cannot import shared texture" << error << eglQueryString( m_eglDisplay, EGL_VENDOR );
#endif
		return false;
	}
	f->glGenTextures( 1, &m_sharedTexture );
#ifdef _WIN64
	f->glBindTexture( GL_TEXTURE_2D, m_sharedTexture );
	if ( !eglBindTexImage( m_eglDisplay, m_eglSurface, EGL_BACK_BUFFER ) )
	{
		releaseSharedSurface();
		return false;
	}
#else
#if defined( _M_IX86 )
	f->glGenRenderbuffers( 1, &m_externalRenderbuffer );
#endif
	f->glGenFramebuffers( 1, &m_externalFramebuffer );
	bool bound = false;
#if defined( _M_IX86 )
	if ( m_sharedTexture && m_externalRenderbuffer && m_externalFramebuffer )
#else
	if ( m_sharedTexture && m_externalFramebuffer )
#endif
	{
		f->glBindTexture( GL_TEXTURE_2D, m_sharedTexture );
		f->glTexParameteri( GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT );
		f->glTexParameteri( GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT );
		f->glTexParameteri( GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST );
		f->glTexParameteri( GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST );
		bound = eglBindTexImage( m_eglDisplay, m_eglSurface, EGL_BACK_BUFFER ) == EGL_TRUE;
	}
	if ( !bound )
	{
#if defined( _M_IX86 )
		qWarning() << "Cannot bind shared texture";
#endif
		f->glDeleteTextures( 1, &m_sharedTexture );
#if defined( _M_IX86 )
		f->glDeleteRenderbuffers( 1, &m_externalRenderbuffer );
		m_externalRenderbuffer = 0;
#endif
		f->glDeleteFramebuffers( 1, &m_externalFramebuffer );
		eglDestroySurface( m_eglDisplay, m_eglSurface );
		m_sharedTexture = 0;
		m_externalFramebuffer = 0;
		m_eglSurface = nullptr;
		return false;
	}
#endif
	f->glBindTexture( GL_TEXTURE_2D, 0 );
	const GLuint texture = m_sharedTexture;
#else
	const GLuint texture = m_externalTexture;
#endif
#if !defined( Q_OS_WIN ) || !defined( _M_IX86 )
	f->glGenRenderbuffers( 1, &m_externalRenderbuffer );
#endif
#if !defined( Q_OS_WIN ) || defined( _WIN64 )
	f->glGenFramebuffers( 1, &m_externalFramebuffer );
#endif

	f->glBindRenderbuffer( GL_RENDERBUFFER, m_externalRenderbuffer );
	f->glRenderbufferStorage( GL_RENDERBUFFER, GL_DEPTH24_STENCIL8, uiRoundUpPowerOfTwo( m_width ), uiRoundUpPowerOfTwo( m_height ) );
	f->glBindRenderbuffer( GL_RENDERBUFFER, 0 );

	f->glBindFramebuffer( GL_FRAMEBUFFER, m_externalFramebuffer );
#ifdef Q_OS_MAC
	// Under -metal (tometal) the engine's texture is an IOSurface, which GL binds only as a rectangle
	// texture; BlackMesaUIInstance marks those names with the top bit.
	f->glFramebufferTexture2D( GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, ( texture & 0x80000000u ) ? 0x84F5 /* GL_TEXTURE_RECTANGLE */ : GL_TEXTURE_2D,
		texture & 0x7FFFFFFFu, 0 );
#else
	f->glFramebufferTexture2D( GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, texture, 0 );
#endif
	f->glFramebufferRenderbuffer( GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, m_externalRenderbuffer );
	f->glFramebufferRenderbuffer( GL_FRAMEBUFFER, GL_STENCIL_ATTACHMENT, GL_RENDERBUFFER, m_externalRenderbuffer );
	f->glBindFramebuffer( GL_FRAMEBUFFER, 0 );

	m_lastExternalTexture = m_externalTexture;
	return false;
}

void BlackMesaUIRenderer::aboutToQuit()
{
	QMutexLocker lock( &m_quitMutex );
	m_quit = true;
}

void BlackMesaUIRenderer::render( QMutexLocker *lock )
{
	QOpenGLFunctions *f = m_context->functions();

	if ( Q_UNLIKELY( m_bNeedsBlitProgram ) )
	{
		if ( !m_context->makeCurrent( m_surface ) )
		{
			qWarning() << "Failed To Make Context Current On Render Thread";
			m_cond.wakeOne();
			return;
		}

		m_blitProgram = QSharedPointer<QOpenGLShaderProgram>( new QOpenGLShaderProgram );
		m_blitProgram->addCacheableShaderFromSourceFile( QOpenGLShader::Vertex, ":/GLSL/BlitFrameBufferVertexShader.glsl" );
		m_blitProgram->addCacheableShaderFromSourceFile( QOpenGLShader::Fragment, ":/GLSL/BlitFrameBufferFragmentShader.glsl" );
		m_blitProgram->bindAttributeLocation( "attributePosition", 0 );
		m_blitProgram->bindAttributeLocation( "attributeUV", 1 );
		m_blitProgram->link();
		m_bNeedsBlitProgram = false;
	}

#if defined( Q_OS_WIN ) && !defined( _WIN64 )
	if ( !m_eglConfig || !m_eglDisplay )
	{
		QPlatformNativeInterface *native = QGuiApplication::platformNativeInterface();
		if ( native )
		{
			m_eglDisplay = native->nativeResourceForContext( "eglDisplay", m_context );
			m_eglConfig = native->nativeResourceForContext( "eglConfig", m_context );
		}
	}
#endif
	ensureInternalFramebufferObject();

	m_renderControl->sync();
	m_cond.wakeOne();

#ifdef Q_OS_MAC
	// Qt Quick's batch renderer can inherit a color-mask/blend state from the
	// shared engine context on CGL. Translucent QML fills then write RGB with
	// alpha left at 0, so the console/dialog skrim never composites.
	f->glColorMask( GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE );
	f->glDisable( GL_DEPTH_TEST );
	f->glEnable( GL_BLEND );
	f->glBlendFunc( GL_ONE, GL_ONE_MINUS_SRC_ALPHA );
	f->glClearColor( 0.0f, 0.0f, 0.0f, 0.0f );
#endif
	m_renderControl->render();
	f->glFinish();

	qint64 startTime = QDateTime::currentMSecsSinceEpoch();
	qint64 elapsed = 0;
	do
	{
#if defined( _WIN32 ) && defined( _M_IX86 )
		unsigned int spinCount = 0;
#endif
		if ( m_pEngineClient->CompareExchangeShareableTextureLock( SHAREABLE_TEXTURE_LOCK_UI, 0 ) == 0 )
		{
			ensureExternalFramebufferObject();
#ifdef Q_OS_WIN
			if ( !m_externalFramebuffer )
			{
				m_pEngineClient->CompareExchangeShareableTextureLock( 0, SHAREABLE_TEXTURE_LOCK_UI );
				break;
			}
#endif

#if defined( _WIN32 ) && defined( _M_IX86 )
			const QVector2D region( (float)m_width / uiRoundUpPowerOfTwo( m_width ),
				(float)m_height / uiRoundUpPowerOfTwo( m_height ) );
			const QVector2D uvRegion = QVector2D( qCeil( region.x() * 256.0f ), qCeil( region.y() * 256.0f ) ) / 256.0f;
#else
			QVector2D uvRegion( (int)ceil( (float)m_width / (float)uiRoundUpPowerOfTwo( m_width ) * 256.0 ) / 256.0f,
				(int)ceil( (float)m_height / (float)uiRoundUpPowerOfTwo( m_height ) * 256.0 ) / 256.0f );
#endif

			f->glBindFramebuffer( GL_FRAMEBUFFER, m_externalFramebuffer );
			f->glViewport( 0, uiRoundUpPowerOfTwo( m_height ) - m_height, m_width, m_height );
			f->glBindBuffer( GL_ARRAY_BUFFER, 0 );
			f->glBindBuffer( GL_ELEMENT_ARRAY_BUFFER, 0 );
			f->glClear( GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT );

			m_blitProgram->bind();
			m_blitProgram->enableAttributeArray( 0 );
			m_blitProgram->enableAttributeArray( 1 );
			m_blitProgram->setAttributeArray( 0, g_attributePositionArray, 2 );
			m_blitProgram->setAttributeArray( 1, g_attributeUVArray, 2 );
			f->glBindTexture( GL_TEXTURE_2D, m_internalTexture );
			m_blitProgram->setUniformValue( "textureSampler2D", 0 );
			m_blitProgram->setUniformValue( "uvRegion", uvRegion );
			f->glDrawArrays( GL_TRIANGLES, 0, 6 );
			f->glBindTexture( GL_TEXTURE_2D, 0 );
			m_blitProgram->disableAttributeArray( 0 );
			m_blitProgram->disableAttributeArray( 1 );
			m_blitProgram->release();

			f->glBindFramebuffer( GL_FRAMEBUFFER, 0 );
			f->glFinish();

			m_pEngineClient->CompareExchangeShareableTextureLock( 0, SHAREABLE_TEXTURE_LOCK_UI );
			break;
		}

#if !defined( _WIN32 ) || !defined( _M_IX86 )
		unsigned int spinCount = 0;
#endif
		do
		{
			elapsed = QDateTime::currentMSecsSinceEpoch() - startTime;
#if defined( _WIN32 ) && defined( _M_IX86 )
			const unsigned int remaining = 0x10000u - qMin( 0xffffu, spinCount );
			const unsigned int highestBit = 31u - qCountLeadingZeroBits( remaining );
			const unsigned int yieldInterval = qMax( 1u, ( 1u << highestBit ) >> 1 );
			_mm_pause();
#elif defined( _MSC_VER )
			unsigned long bit;
			_BitScanReverse( &bit, 0x10000 - qMin( spinCount, 0xffffu ) );
			unsigned int yieldInterval = ( 1u << bit ) >> 1;
			_mm_pause();
#else
			unsigned int yieldInterval = ( 1u << ( 31 - __builtin_clz( 0x10000 - qMin( spinCount, 0xffffu ) ) ) ) >> 1;
#if defined( __i386__ ) || defined( __x86_64__ )
			__builtin_ia32_pause();
#elif defined( __aarch64__ )
			__asm__ __volatile__( "yield" );
#endif
#endif
#if !defined( _WIN32 ) || !defined( _M_IX86 )
			if ( !yieldInterval )
				yieldInterval = 1;
#endif
			if ( spinCount % yieldInterval == 0 )
				QThread::usleep( 0 );
			++spinCount;
		}
		while ( m_pEngineClient->LoadShareableTextureLock() != 0 && elapsed < 200 );
	}
	while ( elapsed < 200 );

	if ( lock )
		lock->unlock();

	QMutexLocker quitLock( &m_quitMutex );
}

bool BlackMesaUIRenderer::event( QEvent *e )
{
	const ushort type = e->type();
	switch ( type )
	{
	case INITIALIZE:
	case RENDER:
	case CLEANUP:
		{
			QMutexLocker lock( &m_mutex );
#if defined( _WIN32 ) && defined( _M_IX86 )
			switch ( type )
			{
			case INITIALIZE: initialize(); break;
			case RENDER: render( &lock ); break;
			default: cleanup(); break;
			}
#else
			if ( type == RENDER )
				render( &lock );
			else if ( type == CLEANUP )
				cleanup();
			else
				initialize();
#endif
		}
		return true;
	default:
		return QObject::event( e );
	}
}
