//========= Copyright Valve Corporation, All rights reserved. ============//
//                       TOGL CODE LICENSE
//
//  Copyright 2011-2014 Valve Corporation
//  All Rights Reserved.
//
//  Permission is hereby granted, free of charge, to any person obtaining a copy
//  of this software and associated documentation files (the "Software"), to deal
//  in the Software without restriction, including without limitation the rights
//  to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
//  copies of the Software, and to permit persons to whom the Software is
//  furnished to do so, subject to the following conditions:
//
//  The above copyright notice and this permission notice shall be included in
//  all copies or substantial portions of the Software.
//
//  THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
//  IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
//  FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
//  AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
//  LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
//  OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN
//  THE SOFTWARE.
//
// cglmprogram.cpp
//
//===============================================================================

#include "togl/rendermechanism.h"

#include "filesystem.h"
#include "tier1/fmtstr.h"
#include "tier1/KeyValues.h"
#include "tier0/fasttimer.h"
#include "tier1/checksum_md5.h"
#include "tier1/lzss.h"

#if GLMDEBUG && defined( _MSC_VER )
#include <direct.h>
#endif

// memdbgon -must- be the last include file in a .cpp file.
#include "tier0/memdbgon.h"

// GLSL text stays around (LZSS-compressed) until CGLMShaderPair::SetProgramPair compiles it
#define GLM_FREE_SHADER_TEXT 0

//===============================================================================

// GLSL text up to this size is kept LZSS-compressed between Compile and SetProgramPair
#define GLM_MAX_COMPRESSED_SHADER_TEXT ( 192 * 1024 )

static CLZSS s_ShaderTextLZSS;

// linked program binaries read from and written to the shader cache
#if !defined( __linux__ ) || !defined( __i386__ )
static unsigned char s_ProgramBinary[ 2 * 1024 * 1024 ];
#endif

ConVar	gl_use_glsl_text_compression( "gl_use_glsl_text_compression", "1", FCVAR_RELOAD_MATERIALS | FCVAR_RELOAD_TEXTURES | FCVAR_MATERIAL_SYSTEM_THREAD );
ConVar	gl_shaderpair_cacherows_lg2( "gl_paircache_rows_lg2", "10");		// 10 is minimum
ConVar	gl_shaderpair_cacheways_lg2( "gl_paircache_ways_lg2", "5");		// 5 is minimum
ConVar	gl_shaderpair_cachelog( "gl_shaderpair_cachelog", "0" );

static CCycleCount	gShaderCompileTime;
static int			gShaderCompileCount = 0;
static CCycleCount	gShaderCompileQueryTime;
static CCycleCount	gShaderLinkTime;
static int			gShaderLinkCount = 0;
static CCycleCount	gShaderLinkQueryTime;
CON_COMMAND( gl_shader_compile_time_dump, "Dump  stats shader compile time." )
{
	ConMsg( "Shader Compile Time: %u ms (Count: %d) / Query: %u ms \n", (uint32)gShaderCompileTime.GetMilliseconds(), gShaderCompileCount, (uint32)gShaderCompileQueryTime.GetMilliseconds() );
	ConMsg( "Shader Link Time   : %u ms (Count: %d) / Query: %u ms \n", (uint32)gShaderLinkTime.GetMilliseconds(), gShaderLinkCount, (uint32)gShaderLinkQueryTime.GetMilliseconds() );
}

//===============================================================================


GLenum	GLMProgTypeToARBEnum( EGLMProgramType type )
{
	GLenum	result = 0;
	switch(type)
	{
		case	kGLMVertexProgram:		result = GL_VERTEX_PROGRAM_ARB; break;
		case	kGLMFragmentProgram:	result = GL_FRAGMENT_PROGRAM_ARB; break;
		default:	Assert( !"bad program type"); result = 0; break;
	}
	return result;
}

GLenum	GLMProgTypeToGLSLEnum( EGLMProgramType type )
{
	GLenum	result = 0;
	switch(type)
	{
		case	kGLMVertexProgram:		result = GL_VERTEX_SHADER_ARB; break;
		case	kGLMFragmentProgram:	result = GL_FRAGMENT_SHADER_ARB; break;
		default:	Assert( !"bad program type"); result = 0; break;
	}
	return result;
}

CGLMProgram::CGLMProgram( GLMContext *ctx, EGLMProgramType type )
{
	m_ctx = ctx;
	m_ctx->CheckCurrent();

	m_type		= type;
	m_nHashTag	= rand() ^ ( rand() << 15 );
	m_text		= NULL;	// no text yet
	
#if GLMDEBUG
	m_editable	= NULL;
#endif

	memset( &m_descs, 0, sizeof( m_descs ) );

	m_samplerMask    = 0;	// dxabstract sets this field later
	m_samplerTypes   = 0;
	m_fragDataMask   = 0;
	m_numDrawBuffers = 0;
	memset( &m_drawBuffers, 0, sizeof( m_drawBuffers ) );

	m_maxSamplers    = GLM_SAMPLER_COUNT;
	m_nNumUsedSamplers = GLM_SAMPLER_COUNT;
	m_maxVertexAttrs = kGLMVertexAttributeIndexMax;

#ifndef __wasi__
	// create an ARB vp/fp program object name.  No need to bind it yet.
	GLMShaderDesc *arbDesc = &m_descs[ kGLMARB ];
	Assert(gGL);
	gGL->glGenProgramsARB( 1, &arbDesc->m_object.arb );
#endif

#ifndef OSX
	// create a GLSL shader object.
	GLMShaderDesc *glslDesc = &m_descs[ kGLMGLSL ];
	GLenum glslStage = GLMProgTypeToGLSLEnum( m_type );

	glslDesc->m_object.glsl = (decltype(glslDesc->m_object.glsl))gGL->glCreateShader( glslStage );
#endif

	m_shaderName[0] = '\0';

	m_bTranslatedProgram = false;

	m_nCentroidMask = 0;
	m_nShadowDepthSamplerMask = 0;

	m_labelName[0]	= '\0';
	m_labelIndex	= -1;
	m_labelCombo	= -1;

	// no text has arrived yet.  That's done in SetProgramText.
}

CGLMProgram::~CGLMProgram( )
{
	m_ctx->CheckCurrent();
	
#ifndef __wasi__
	// if there is an arb program, delete it
	GLMShaderDesc *arbDesc = &m_descs[ kGLMARB ];
	if (arbDesc->m_object.arb)
	{
		gGL->glDeleteProgramsARB( 1, &arbDesc->m_object.arb );
		arbDesc->m_object.arb = 0;
	}
	
#endif
	// if there is a GLSL shader, delete it
	GLMShaderDesc *glslDesc = &m_descs[kGLMGLSL];
	if (glslDesc->m_object.glsl)
	{
		gGL->glDeleteShader( (uint)glslDesc->m_object.glsl );	// why do I need a cast here again ?
		glslDesc->m_object.glsl = 0;
	}

#if GLMDEBUG
	if (m_editable)
	{
		delete m_editable;
		m_editable = NULL;
	}
#endif

	if (m_text)
	{
		free( m_text );
		m_text = NULL;
	}
	m_ctx = NULL;
}

enum EShaderSection
{
	kGLMARBVertex,		kGLMARBVertexDisabled,
	kGLMARBFragment,	kGLMARBFragmentDisabled,
	kGLMGLSLVertex,		kGLMGLSLVertexDisabled,
	kGLMGLSLFragment,	kGLMGLSLFragmentDisabled,

};

const char *g_shaderSectionMarkers[] =	// match ordering of enum
{
	"!!ARBvp",	"-!!ARBvp",			// enabled and disabled markers.  so you can have multiple flavors in a blob and activate the one you want.
	"!!ARBfp",	"-!!ARBfp",
	"//GLSLvp",	"-//GLSLvp",
	"//GLSLfp",	"-//GLSLfp",
	NULL
};

void	CGLMProgram::SetShaderName( const char *name )
{
	V_strncpy( m_shaderName, name, sizeof( m_shaderName ) );
}

void	CGLMProgram::SetProgramText( char *text )
{
#ifdef OSX
	// Any retained shader object contains the previous source.
	GLMShaderDesc &glsl = m_descs[kGLMGLSL];
	if ( glsl.m_object.glsl )
	{
		gGL->glDeleteShader( (GLuint)glsl.m_object.glsl );
		glsl.m_object.glsl = 0;
	}
#endif

	// free old text if any
	// clone new text
	// scan newtext to find sections
	// walk sections, and mark descs to indicate where text is at
	
	if (m_text)
	{
		free( m_text );
		m_text = NULL;
	}
	
	// scrub desc text references
	for( int i=0; i<kGLMNumProgramTypes; i++)
	{
		GLMShaderDesc	*desc = &m_descs[i];
		
		desc->m_textPresent = false;
		desc->m_textOffset	= 0;
		desc->m_textLength	= 0;
	}
	
	m_text = strdup( text );
	Assert( m_text != NULL );	

	#if GLMDEBUG
		// create editable text item, if it does not already exist
		if (!m_editable)
		{
			char	*suffix = "";

			switch(m_type)
			{
				case	kGLMVertexProgram:		suffix = ".vsh"; break;
				case	kGLMFragmentProgram:	suffix = ".fsh"; break;
				default:	GLMDebugger();
			}

#ifdef POSIX
            CFmtStr debugShaderPath( "%s/debugshaders/", getenv( "HOME" ) );
#else
			CFmtStr debugShaderPath( "debugshaders/" );
#endif
			_mkdir( debugShaderPath.Access() );
			m_editable = new CGLMEditableTextItem( m_text, strlen(m_text), false, debugShaderPath.Access(), suffix );
			
			// pull our string back from the editable (it has probably munged it)
			if (m_editable->HasData())
			{
				ReloadStringFromEditable();
			}
		}
	#endif

	
	// scan the text and find sections
	CGLMTextSectioner		sections( m_text, strlen( m_text ), g_shaderSectionMarkers );
	
	int sectionCount = sections.Count();
	for( int i=0; i < sectionCount; i++ )
	{
		uint subtextOffset	= 0;
		uint subtextLength	= 0;
		int markerIndex		= 0;
		
		sections.GetSection( i, &subtextOffset, &subtextLength, &markerIndex );

#ifdef __wasi__
        // the WASI renderer consumes GLSL sections exclusively.
        if(markerIndex == kGLMARBVertex || markerIndex == kGLMARBFragment) {
            continue;
        }
#endif
		// act on the section
		GLMShaderDesc *desc = NULL;
		switch( m_type )
		{
			case kGLMVertexProgram:
				switch( markerIndex )
				{
					case	kGLMARBVertex:
					case	kGLMGLSLVertex:
						desc = &m_descs[ (markerIndex==kGLMARBVertex) ? kGLMARB : kGLMGLSL];

						// these steps are generic across both langs
						desc->m_textPresent	= true;
						desc->m_textOffset	= subtextOffset;
						desc->m_textLength	= subtextLength;
						desc->m_compiled	= false;
						desc->m_valid		= false;
					break;

					case	kGLMARBVertexDisabled:
					case	kGLMGLSLVertexDisabled:
						// ignore quietly
					break;
					
					default: Assert(!"Mismatched section marker seen in SetProgramText (VP)"); break;
				}
			break;
			
			case kGLMFragmentProgram:
				switch( markerIndex )
				{
					case	kGLMARBFragment:
					case	kGLMGLSLFragment:
						desc = &m_descs[ (markerIndex==kGLMARBFragment) ? kGLMARB : kGLMGLSL];

						// these steps are generic across both langs
						desc->m_textPresent	= true;
						desc->m_textOffset	= subtextOffset;
						desc->m_textLength	= subtextLength;
						desc->m_compiled	= false;
						desc->m_valid		= false;
					break;

					case	kGLMARBFragmentDisabled:
					case	kGLMGLSLFragmentDisabled:
						// ignore quietly
					break;
					
					default: Assert(!"Mismatched section marker seen in SetProgramText (VP)"); break;
				}
			break;			
		}
	}

	// find the label string
	// example:
	// trans#2871 label:vs-file vertexlit_and_unlit_generic_vs20 vs-index 294912 vs-combo 1234

	strcpy( m_labelName, "undefined<>:\\\"/\\|?*" );
	m_labelIndex = 0;
	m_labelCombo = 0;

	char *lineStr = strstr( m_text, "// trans#" );
	if (lineStr)
	{
		int		scratch = -1;
		
		if (this->m_type == kGLMVertexProgram)
		{
			sscanf( lineStr, "// trans#%d label:vs-file %s vs-index %d vs-combo %d", &scratch, m_labelName, &m_labelIndex, &m_labelCombo );
		}
		else
		{
			sscanf( lineStr, "// trans#%d label:ps-file %s ps-index %d ps-combo %d", &scratch, m_labelName, &m_labelIndex, &m_labelCombo );
		}
	}

	MD5Context_t md5Context;
	unsigned char digest[MD5_DIGEST_LENGTH];
	MD5Init( &md5Context );
	MD5Update( &md5Context, (const unsigned char *)m_labelName, strlen( m_labelName ) + 1 );
	MD5Update( &md5Context, (const unsigned char *)&m_labelIndex, sizeof( m_labelIndex ) );
	MD5Update( &md5Context, (const unsigned char *)&m_labelCombo, sizeof( m_labelCombo ) );
	MD5Final( digest, &md5Context );
	MD5_ToBase36( digest, m_szLabelHash );
}

void	CGLMProgram::CompileActiveSources	( void )
{
	// compile everything we have text for
	for( int i=0; i<kGLMNumProgramTypes; i++)
	{
		if (m_descs[i].m_textPresent)
		{
			Compile( (EGLMProgramLang)i );
		}
	}
}

void	CGLMProgram::Compile( EGLMProgramLang lang )
{
	static bool bTimeShaderCompiles = (CommandLine()->FindParm( "-gl_time_shader_compiles" ) != 0);
	// If using "-gl_time_shader_compiles", keeps track of total cycle count spent on shader compiles.
	CFastTimer shaderCompileTimer;
	if (bTimeShaderCompiles)
	{
		shaderCompileTimer.Start();
	}
	
	bool noisy = false; noisy;
	int loglevel = gl_shaderpair_cachelog.GetInt();
	
	switch( lang )
	{
#ifdef __wasi__
        case kGLMARB:
            return;
#else
		case kGLMARB:
		{
			GLMShaderDesc *arbDesc;
			
			arbDesc = &m_descs[ kGLMARB ];
			
			// make sure no GLSL program is set up
			gGL->glUseProgram(0);
			// bind our program container to context
			GLenum arbTarget = GLMProgTypeToARBEnum( m_type );

			glSetEnable( arbTarget, true );							// unclear if I need this to compile or just to draw...

			gGL->glBindProgramARB( arbTarget, arbDesc->m_object.arb );	// object created or just re-bound

			char *section = m_text + arbDesc->m_textOffset;
			char *lastCharOfSection = section + arbDesc->m_textLength;	// actually it's one past the last textual character
			lastCharOfSection;

			#if GLMDEBUG				
				if(noisy)
				{
					GLMPRINTF((">-D- CGLMProgram::Compile submitting following text for ARB %s program (name %d) ---------------------",
						arbTarget == GL_FRAGMENT_PROGRAM_ARB ? "fragment" : "vertex",
						arbDesc->m_object.arb ));

					// we don't have a "print this many chars" call yet
					// just temporarily null terminate the text we want to print
					
					char saveChar = *lastCharOfSection;
					
					*lastCharOfSection= 0;
					GLMPRINTTEXT(( section, eDebugDump ));
					*lastCharOfSection= saveChar;

					GLMPRINTF(("<-D- CGLMProgram::Compile ARB EOT--" ));
				}
			#endif

			gGL->glProgramStringARB( arbTarget, GL_PROGRAM_FORMAT_ASCII_ARB, arbDesc->m_textLength, section );
			arbDesc->m_compiled = true;	// compiled but not necessarily valid
			
			CheckValidity( lang );
			// leave it bound n enabled, don't care (draw will sort it all out)
		}
		break;

#endif
		case kGLMGLSL:
		{
			GLMShaderDesc *glslDesc;
			
			glslDesc = &m_descs[ kGLMGLSL ];

			GLenum glslStage = GLMProgTypeToGLSLEnum( m_type );
			glslStage;
#ifndef OSX
#ifndef __wasi__
			// there's no binding to do for GLSL.  but make sure no ARB stuff is bound for tidiness.
			glSetEnable( GL_VERTEX_PROGRAM_ARB, false );
			glSetEnable( GL_FRAGMENT_PROGRAM_ARB, false );	// add check errors on these
			
			gGL->glBindProgramARB( GL_VERTEX_PROGRAM_ARB, 0 );
			gGL->glBindProgramARB( GL_FRAGMENT_PROGRAM_ARB, 0 );

#endif
			// no GLSL program either
			gGL->glUseProgram(0);
#endif
			// SetProgramPair compiles the text later. Preparing it here must preserve the macOS program binding.
			if ( gl_use_glsl_text_compression.GetBool() )
			{
				if ( glslDesc->m_textLength < GLM_MAX_COMPRESSED_SHADER_TEXT )
				{
					unsigned char compressedText[ GLM_MAX_COMPRESSED_SHADER_TEXT ];
					unsigned int nCompressedSize = 0;
					s_ShaderTextLZSS.CompressNoAlloc( (unsigned char *)m_text + glslDesc->m_textOffset, glslDesc->m_textLength + 1, compressedText, &nCompressedSize );
					if ( nCompressedSize )
					{
						free( m_text );
						m_text = (char *)malloc( nCompressedSize );
						memcpy( m_text, compressedText, nCompressedSize );
					}
				}
			}

			glslDesc->m_compiled = true;
		}
		break;
	}

	if (bTimeShaderCompiles)
	{
		shaderCompileTimer.End();
		gShaderCompileTime += shaderCompileTimer.GetDuration();
		gShaderCompileCount++;
	}
}

#if GLMDEBUG

	bool CGLMProgram::PollForChanges( void )
	{
		bool result = false;
		if (m_editable)
		{
			result = m_editable->PollForChanges();
		}
		return result;
	}

	void	CGLMProgram::ReloadStringFromEditable( void )
	{
		uint	dataSize=0;
		char	*data=NULL;
		
		m_editable->GetCurrentText( &data, &dataSize );
		
		char *buf = (char *)malloc( dataSize+1 );	// we will NULL terminate it, since the mirror copy might not be
		memcpy( buf, data, dataSize );
		buf[dataSize] = 0;
		
		SetProgramText( buf );
		
		free( buf );
	}

	bool	CGLMProgram::SyncWithEditable( void )
	{
		bool result = false;
		
		if (m_editable->PollForChanges())
		{
			ReloadStringFromEditable();

			CompileActiveSources();
			
			// invalidate shader pair cache entries using this shader..
			m_ctx->m_pairCache->PurgePairsWithShader( this );
			
			result = true;	// result true means "it changed"
		}
		return result;
	}
	
#endif


// attributes which are general to both stages
//	VP and FP:
//	
//	0x88A0         PROGRAM_INSTRUCTIONS_ARB                         VP  FP
//	0x88A1         MAX_PROGRAM_INSTRUCTIONS_ARB                     VP  FP
//	0x88A2         PROGRAM_NATIVE_INSTRUCTIONS_ARB                  VP  FP
//	0x88A3         MAX_PROGRAM_NATIVE_INSTRUCTIONS_ARB              VP  FP
//	
//	0x88A4         PROGRAM_TEMPORARIES_ARB                          VP  FP
//	0x88A5         MAX_PROGRAM_TEMPORARIES_ARB                      VP  FP
//	0x88A6         PROGRAM_NATIVE_TEMPORARIES_ARB                   VP  FP
//	0x88A7         MAX_PROGRAM_NATIVE_TEMPORARIES_ARB               VP  FP
//	
//	0x88A8         PROGRAM_PARAMETERS_ARB                           VP  FP
//	0x88A9         MAX_PROGRAM_PARAMETERS_ARB                       VP  FP
//	0x88AA         PROGRAM_NATIVE_PARAMETERS_ARB                    VP  FP
//	0x88AB         MAX_PROGRAM_NATIVE_PARAMETERS_ARB                VP  FP
//	
//	0x88AC         PROGRAM_ATTRIBS_ARB                              VP  FP
//	0x88AD         MAX_PROGRAM_ATTRIBS_ARB                          VP  FP
//	0x88AE         PROGRAM_NATIVE_ATTRIBS_ARB                       VP  FP
//	0x88AF         MAX_PROGRAM_NATIVE_ATTRIBS_ARB                   VP  FP
//	
//	0x88B4         MAX_PROGRAM_LOCAL_PARAMETERS_ARB                 VP  FP
//	0x88B5         MAX_PROGRAM_ENV_PARAMETERS_ARB                   VP  FP
//	0x88B6         PROGRAM_UNDER_NATIVE_LIMITS_ARB                  VP  FP
//
//	VP only:
//	
//	0x88B0         PROGRAM_ADDRESS_REGISTERS_ARB                    VP
//	0x88B1         MAX_PROGRAM_ADDRESS_REGISTERS_ARB                VP
//	0x88B2         PROGRAM_NATIVE_ADDRESS_REGISTERS_ARB             VP
//	0x88B3         MAX_PROGRAM_NATIVE_ADDRESS_REGISTERS_ARB         VP
//	
//	FP only:
//	
//	0x8805         PROGRAM_ALU_INSTRUCTIONS_ARB                         FP
//	0x880B         MAX_PROGRAM_ALU_INSTRUCTIONS_ARB                     FP
//	0x8808         PROGRAM_NATIVE_ALU_INSTRUCTIONS_ARB                  FP
//	0x880E         MAX_PROGRAM_NATIVE_ALU_INSTRUCTIONS_ARB              FP

//	0x8806         PROGRAM_TEX_INSTRUCTIONS_ARB                         FP
//	0x880C         MAX_PROGRAM_TEX_INSTRUCTIONS_ARB                     FP
//	0x8809         PROGRAM_NATIVE_TEX_INSTRUCTIONS_ARB                  FP
//	0x880F         MAX_PROGRAM_NATIVE_TEX_INSTRUCTIONS_ARB              FP

//	0x8807         PROGRAM_TEX_INDIRECTIONS_ARB                         FP
//	0x880D         MAX_PROGRAM_TEX_INDIRECTIONS_ARB                     FP
//	0x880A         PROGRAM_NATIVE_TEX_INDIRECTIONS_ARB                  FP
//	0x8810         MAX_PROGRAM_NATIVE_TEX_INDIRECTIONS_ARB              FP

struct GLMShaderLimitDesc
{
	GLenum	m_valueEnum;
	GLenum	m_limitEnum;
	const char	*m_debugName;
	char	m_flags;
	// m_flags - 0x01 for VP, 0x02 for FP, or set both if applicable to both
};

// macro to help make the table of what to check
#ifndef	LMD
#define	LMD( val, flags )	{ GL_PROGRAM_##val##_ARB, GL_MAX_PROGRAM_##val##_ARB, #val, flags }
#else
#error you need to use a different name for this macro.
#endif

GLMShaderLimitDesc	g_glmShaderLimitDescs[] = 
{
	// VP and FP..
	LMD( INSTRUCTIONS,				3 ),
	LMD( NATIVE_INSTRUCTIONS,		3 ),
	LMD( NATIVE_TEMPORARIES,		3 ),
	LMD( PARAMETERS,				3 ),
	LMD( NATIVE_PARAMETERS,			3 ),
	LMD( ATTRIBS,					3 ),
	LMD( NATIVE_ATTRIBS,			3 ),

	// VP only..
	LMD( ADDRESS_REGISTERS,			1 ),
	LMD( NATIVE_ADDRESS_REGISTERS,	1 ),

	// FP only..
	LMD( ALU_INSTRUCTIONS,			2 ),
	LMD( NATIVE_ALU_INSTRUCTIONS,	2 ),
	LMD( TEX_INSTRUCTIONS,			2 ),
	LMD( NATIVE_TEX_INSTRUCTIONS,	2 ),
	LMD( TEX_INDIRECTIONS,			2 ),
	LMD( NATIVE_TEX_INDIRECTIONS,	2 ),
	
	{ 0, 0, NULL, 0 }
};

#undef LMD

bool CGLMProgram::CheckValidity( EGLMProgramLang lang )
{
	static char *targnames[] = { "vertex", "fragment" };

	static bool bTimeShaderCompiles = (CommandLine()->FindParm( "-gl_time_shader_compiles" ) != 0);
	// If using "-gl_time_shader_compiles", keeps track of total cycle count spent on shader compiles.
	CFastTimer shaderCompileTimer;
	if (bTimeShaderCompiles)
	{
		shaderCompileTimer.Start();
	}

	bool bValid = false;

	switch(lang)
	{
#ifdef __wasi__
        case kGLMARB:
            return false;
#else
		case kGLMARB:
		{
			GLMShaderDesc *arbDesc;
			arbDesc = &m_descs[ kGLMARB ];
			
			GLenum arbTarget = GLMProgTypeToARBEnum( m_type );

			Assert( arbDesc->m_compiled );
			
			arbDesc->m_valid = true;	// assume success til we see otherwise

			// assume program is bound.  is there anything wrong with it ?

			GLint isNative=0;
			gGL->glGetProgramivARB( arbTarget, GL_PROGRAM_UNDER_NATIVE_LIMITS_ARB, &isNative );
			
			// If the program is over the hardware's limits, print out some information
			if (isNative!=1)
			{
				arbDesc->m_valid = false;
				
				// check everything we can check
				char checkmask = (1<<m_type);	// 1 for VP, 2 for FP
				
				for( GLMShaderLimitDesc *desc = g_glmShaderLimitDescs; desc->m_valueEnum !=0; desc++ )
				{
					if ( desc->m_flags & checkmask )
					{
						// test it
						GLint value = 0;
						GLint limit = 0;
						gGL->glGetProgramivARB(arbTarget, desc->m_valueEnum, &value);
						
						gGL->glGetProgramivARB(arbTarget, desc->m_limitEnum, &limit);
						
						if (value > limit)
						{
							GLMPRINTF(("-D- Invalid %s program: program has %d %s; limit is %d", targnames[ m_type ], value, desc->m_debugName, limit ));
						}
					}
				}
			}

			// syntax error check
			GLint errorLine;
			gGL->glGetIntegerv( GL_PROGRAM_ERROR_POSITION_ARB, &errorLine );

			if ( errorLine!=-1 )
			{
				const GLubyte* errorString = gGL->glGetString(GL_PROGRAM_ERROR_STRING_ARB); errorString;
				GLMPRINTF(( "-D- Syntax error in ARB %s program: %s",targnames[ m_type ], errorString ));
				arbDesc->m_valid = false;
			}
			if (!arbDesc->m_valid)
			{
				char *temp = strdup(m_text);
				temp[ arbDesc->m_textOffset + arbDesc->m_textLength ] = 0;
				GLMPRINTF(("-D- ----- ARB compile failed; bad source follows -----" ));
				GLMPRINTTEXT(( temp + arbDesc->m_textOffset, eDebugDump, GLMPRINTTEXT_NUMBEREDLINES ));
				GLMPRINTF(("-D- -----end-----" ));
				free( temp );
			}
			
			bValid = arbDesc->m_valid;
		}
		break;
		
#endif
		case kGLMGLSL:
		{
			GLMShaderDesc *glslDesc;
			glslDesc = &m_descs[ kGLMGLSL ];

			Assert( glslDesc->m_compiled );

			// compile errors are reported by CGLMShaderPair::SetProgramPair, which compiles the text
			glslDesc->m_valid = true;

			bValid = glslDesc->m_valid;
		}
		break;
	}

	if ( !bValid )
	{
		GLMDebugPrintf( "Compile of \"%s\" Failed:\n%s\n", m_shaderName, m_text ? m_text : "" );
	}
	AssertOnce( bValid );

	if (bTimeShaderCompiles)
	{
		shaderCompileTimer.End();
		gShaderCompileQueryTime += shaderCompileTimer.GetDuration();
	}

	return bValid;
}

void	CGLMProgram::LogSlow( EGLMProgramLang lang )
{
	// find the desc, see if it's marked
	GLMShaderDesc *desc = &m_descs[ lang ];

	if (!desc->m_slowMark)
	{
#if !GLM_FREE_SHADER_TEXT
		// log it
		printf(	"\n-------------- Slow %s ( CGLMProgram @ %p, lang %s, name %d ) : \n%s \n",
				m_type==kGLMVertexProgram ? "VS" : "FS",
				this,
				lang==kGLMGLSL ? "GLSL" : "ARB",
				(int)(lang==kGLMGLSL ? (int)desc->m_object.glsl : (int)desc->m_object.arb),
				m_text
		);
#endif
	}
	else	// complain on a decreasing basis (powers of two)
	{
		if ( (desc->m_slowMark & (desc->m_slowMark-1)) == 0 )
		{
			// short blurb
			printf(	"\n               Slow %s ( CGLMProgram @ %p, lang %s, name %d ) (%d times)",
					m_type==kGLMVertexProgram ? "VS" : "FS",
					this,
					lang==kGLMGLSL ? "GLSL" : "ARB",
					(int)(lang==kGLMGLSL ? (int)desc->m_object.glsl : (int)desc->m_object.arb),
					desc->m_slowMark+1
			);
		}
	}

	// mark it
	desc->m_slowMark++;
		

}

void	CGLMProgram::GetLabelIndexCombo		( char *labelOut, int labelOutMaxChars, int *indexOut, int *comboOut )
{
	// find the label string
	// example:
	// trans#2871 label:vs-file vertexlit_and_unlit_generic_vs20 vs-index 294912 vs-combo 1234
	// Done in SetProgramText
	
	*labelOut = 0;
	*indexOut = -1;

	if ((strlen( m_labelName ) != 0))
	{
		Q_strncpy( labelOut, m_labelName, labelOutMaxChars );
		*indexOut = m_labelIndex;
		*comboOut = m_labelCombo;
	}
}

void	CGLMProgram::GetComboIndexNameString	( char *stringOut, int stringOutMaxChars )		// mmmmmmmm-nnnnnnnn-filename
{
	// find the label string
	// example:
	// trans#2871 label:vs-file vertexlit_and_unlit_generic_vs20 vs-index 294912 vs-combo 1234
	// Done in SetProgramText
	
	*stringOut = 0;

	int len = strlen( m_labelName );
		
	if ( (len+20) < stringOutMaxChars )
	{
		// output formatted version
		sprintf( stringOut, "%08X-%08X-%s", m_labelCombo, m_labelIndex, m_labelName );
	}
}

//===============================================================================


CGLMShaderPair::CGLMShaderPair( GLMContext *ctx  )
{
#ifdef OSX
	m_floatUniforms[kGLMVertexProgram] = NULL;
	m_floatUniforms[kGLMFragmentProgram] = NULL;
#endif
	m_ctx = ctx;
	m_vertexProg = m_fragmentProg = NULL;

	m_program = (decltype(m_program))gGL->glCreateProgram();

	m_locVertexParams = -1;
	m_locVertexBoneParams = -1;
	m_locVertexScreenParams = -1;
	m_nScreenWidthHeight = 0xFFFFFFFF;
	m_locVertexInteger0 = -1;	// "i0"
	memset( m_locVertexBool, 0xFF, sizeof( m_locVertexBool ) );
	memset( m_locFragmentBool, 0xFF, sizeof( m_locFragmentBool ) );
	m_bHasBoolOrIntUniforms = false;
	
	m_locFragmentParams = -1;
	
	m_locFragmentFakeSRGBEnable = -1;
	m_fakeSRGBEnableValue = -1.0f;
	
	memset( m_locSamplers, 0xFF, sizeof( m_locSamplers ) );
	
	m_valid = false;
	m_bCheckLinkStatus = false;
	m_revision = 0;				// bumps to 1 once linked
}

CGLMShaderPair::~CGLMShaderPair( )
{
#ifdef OSX
	free( m_floatUniforms[kGLMVertexProgram] );
	free( m_floatUniforms[kGLMFragmentProgram] );
#endif
	if (m_program)
	{
		gGL->glDeleteProgram( (GLuint)m_program );
		m_program = 0;
	}
}

#ifdef OSX
void CGLMShaderPair::SetFloatUniforms( EGLMProgramType type, int first, int count, const float *values )
{
	const int activeCount = m_NumUniformBufferParams[type];
	count = MIN( count, activeCount - first );
	if ( count <= 0 )
		return;

	float *&uniforms = m_floatUniforms[type];
	if ( !uniforms )
	{
		// A successful link initializes default-block uniforms to zero.
		uniforms = (float *)calloc( activeCount * 4, sizeof(float) );
	}
	const size_t bytes = count * 4 * sizeof(float);
	if ( uniforms && memcmp( uniforms + first * 4, values, bytes ) == 0 )
		return;

	gGL->glUniform4fv( m_UniformBufferParams[type][first], count, values );
	if ( uniforms )
		memcpy( uniforms + first * 4, values, bytes );
}
#endif

bool CGLMShaderPair::ValidateProgramPair()
{
#ifdef OSX
	if ( m_ctx && m_vertexProg && m_vertexProg->m_descs[kGLMGLSL].m_textPresent && !m_vertexProg->m_descs[kGLMGLSL].m_valid )
		m_vertexProg->CheckValidity( kGLMGLSL );
	if ( m_ctx && m_fragmentProg && m_fragmentProg->m_descs[kGLMGLSL].m_textPresent && !m_fragmentProg->m_descs[kGLMGLSL].m_valid )
		m_fragmentProg->CheckValidity( kGLMGLSL );
#else
#line 907
	if ( m_vertexProg && m_vertexProg->m_descs[kGLMGLSL].m_textPresent && !m_vertexProg->m_descs[kGLMGLSL].m_valid )
	{
		m_vertexProg->CheckValidity( kGLMGLSL );
	}
	if (m_fragmentProg && m_fragmentProg->m_descs[kGLMGLSL].m_textPresent && !m_fragmentProg->m_descs[kGLMGLSL].m_valid)
	{
		m_fragmentProg->CheckValidity( kGLMGLSL );
	}
#endif
#ifndef OSX
#line 915
#endif
	
	if ( !m_valid && m_bCheckLinkStatus )
	{
		static bool bTimeShaderCompiles = (CommandLine()->FindParm( "-gl_time_shader_compiles" ) != 0);
		// If using "-gl_time_shader_compiles", keeps track of total cycle count spent on shader compiles.
		CFastTimer shaderCompileTimer;
		if (bTimeShaderCompiles)
		{
			shaderCompileTimer.Start();
		}

		// check for success
		GLint result = 0;
#ifdef OSX
		static const bool bTraceShaderLinks = CommandLine()->FindParm( "-gl_trace_shader_links" ) != 0;
		const double flLinkQueryStart = bTraceShaderLinks ? Plat_FloatTime() : 0.0;
#endif
		gGL->glGetProgramiv( (GLuint)m_program, GL_LINK_STATUS, &result );	// want GL_TRUE
#ifdef OSX
		if ( bTraceShaderLinks )
		{
			const double flLinkQueryEnd = Plat_FloatTime();
			printf( "GL_LINK_STATUS %.6f %.3f %d %s %d %d %s %d %d\n", flLinkQueryEnd,
				( flLinkQueryEnd - flLinkQueryStart ) * 1000.0, result,
				m_vertexProg->m_labelName, m_vertexProg->m_labelIndex, m_vertexProg->m_labelCombo,
				m_fragmentProg->m_labelName, m_fragmentProg->m_labelIndex, m_fragmentProg->m_labelCombo );
		}
#endif
		m_bCheckLinkStatus = false;

		if (result == GL_TRUE)
		{
			// success

			m_valid = true;
			m_revision++;
		}
		else
		{
			GLint length = 0;
			GLint laux = 0;

			// do some digging
			gGL->glGetProgramiv( (GLuint)m_program, GL_INFO_LOG_LENGTH, &length );
			if ( length > 0 )
			{
				GLchar *logString = (GLchar *)malloc( length * sizeof(GLchar) );
				gGL->glGetProgramInfoLog( (GLuint)m_program, length, &laux, logString );

				GLMPRINTF( ("-D- ----- GLSL link failed: \n %s ", logString) );
				free( logString );
			}

			GLMPRINTF( ("-D- -----end-----") );
		}

		if (m_valid)
		{
			gGL->glUseProgram( (GLuint)m_program );

#ifdef OSX
			if ( m_ctx )
				m_ctx->NewLinkedProgram();
#else
#line 975
			m_ctx->NewLinkedProgram();
#endif

			m_locVertexParams = gGL->glGetUniformLocation( (GLuint)m_program, "vc" );
			m_locVertexBoneParams = gGL->glGetUniformLocation( (GLuint)m_program, "vcbones" );
			m_locVertexScreenParams = gGL->glGetUniformLocation( (GLuint)m_program, "vcscreen" );
			m_nScreenWidthHeight = 0xFFFFFFFF;

			m_locVertexInteger0 = gGL->glGetUniformLocation( (GLuint)m_program, "i0" );

			m_bHasBoolOrIntUniforms = false;
			if (m_locVertexInteger0 >= 0)
				m_bHasBoolOrIntUniforms = true;

			for (uint i = 0; i < cMaxVertexShaderBoolUniforms; i++)
			{
				char buf[256];
				V_snprintf( buf, sizeof(buf), "b%d", i );
				m_locVertexBool[i] = gGL->glGetUniformLocation( (GLuint)m_program, buf );
				if (m_locVertexBool[i] != -1)
					m_bHasBoolOrIntUniforms = true;
			}

			for (uint i = 0; i < cMaxFragmentShaderBoolUniforms; i++)
			{
				char buf[256];
				V_snprintf( buf, sizeof(buf), "fb%d", i );
				m_locFragmentBool[i] = gGL->glGetUniformLocation( (GLuint)m_program, buf );
				if (m_locFragmentBool[i] != -1)
					m_bHasBoolOrIntUniforms = true;
			}

			m_locFragmentParams = gGL->glGetUniformLocation( (GLuint)m_program, "pc" );

			for (uint i = 0; i < kGLMNumProgramTypes; i++)
			{
				m_NumUniformBufferParams[i] = 0;

				if (i == kGLMVertexProgram)
				{
					if (m_locVertexParams < 0)
						continue;
				}
				else if (m_locFragmentParams < 0)
					continue;

				const uint nNum = (i == kGLMVertexProgram) ? m_vertexProg->m_descs[kGLMGLSL].m_highWater : m_fragmentProg->m_descs[kGLMGLSL].m_highWater;

				uint j;
				for (j = 0; j < nNum; j++)
				{
					char buf[256];
					V_snprintf( buf, sizeof(buf), "%cc[%i]", "vp"[i], j );
					// Grab the handle of each array element, so we can more efficiently update array elements in the middle.
					int l = m_UniformBufferParams[i][j] = gGL->glGetUniformLocation( (GLuint)m_program, buf );
					if (l < 0)
						break;
				}

				m_NumUniformBufferParams[i] = j;
			}

			m_locFragmentFakeSRGBEnable = gGL->glGetUniformLocation( (GLuint)m_program, "flSRGBWrite" );
			m_fakeSRGBEnableValue = -1.0f;

			for (int sampler = 0; sampler < 16; sampler++)
			{
				char tmp[16];
				sprintf( tmp, "sampler%d", sampler );	// sampler0 .. sampler1.. etc

				GLint nLoc = gGL->glGetUniformLocation( (GLuint)m_program, tmp );
				m_locSamplers[sampler] = nLoc;
				if (nLoc >= 0)
				{
					gGL->glUniform1i( nLoc, sampler );
				}
			}
		}
		else
		{
			m_locVertexParams = -1;
			m_locVertexBoneParams = -1;
			m_locVertexScreenParams = -1;
			m_nScreenWidthHeight = 0xFFFFFFFF;

			m_locVertexInteger0 = -1;
			memset( m_locVertexBool, 0xFF, sizeof(m_locVertexBool) );
			memset( m_locFragmentBool, 0xFF, sizeof(m_locFragmentBool) );
			m_bHasBoolOrIntUniforms = false;

			m_locFragmentParams = -1;
			m_locFragmentFakeSRGBEnable = -1;
			m_fakeSRGBEnableValue = -999;

			memset( m_locSamplers, 0xFF, sizeof(m_locSamplers) );

			m_revision = 0;
		}

		if (bTimeShaderCompiles)
		{
			shaderCompileTimer.End();
			gShaderLinkQueryTime += shaderCompileTimer.GetDuration();
		}
	}
	
	return m_valid;
}

#ifdef OSX
GLuint CGLMShaderPair::CompileGLSLStage( const CGLMProgram *program, GLenum type )
{
	const GLMShaderDesc &desc = program->m_descs[kGLMGLSL];
	unsigned char expandedText[GLM_MAX_COMPRESSED_SHADER_TEXT];
	const GLchar *source = (const GLchar *)expandedText;
	if ( !s_ShaderTextLZSS.Uncompress( (unsigned char *)program->m_text, expandedText ) )
		source = program->m_text + desc.m_textOffset;

	GLuint shader = gGL->glCreateShader( type );
	gGL->glShaderSource( shader, 1, &source, &desc.m_textLength );
	gGL->glCompileShader( shader );

	GLint compiled = GL_FALSE;
	gGL->glGetShaderiv( shader, GL_COMPILE_STATUS, &compiled );
	if ( compiled == GL_TRUE )
		return shader;

	GLint length = 0;
	gGL->glGetShaderiv( shader, GL_INFO_LOG_LENGTH, &length );
	if ( length > 0 )
	{
		GLchar *log = (GLchar *)malloc( length );
		gGL->glGetShaderInfoLog( shader, length, NULL, log );
		Warning( "!-- ToGL, Shader Compile Error: [%s]\n%s\n", program->m_labelName, log );
		free( log );
	}
	gGL->glDeleteShader( shader );
	return 0;
}

// glUseProgram() will be called as a side effect!
bool CGLMShaderPair::SetProgramPair( CGLMProgram *vp, CGLMProgram *fp, const GLuint *workerStages )
#else
#line 1083
// glUseProgram() will be called as a side effect!
bool CGLMShaderPair::SetProgramPair( CGLMProgram *vp, CGLMProgram *fp )
#endif
{
	static bool bTimeShaderCompiles = (CommandLine()->FindParm( "-gl_time_shader_compiles" ) != 0);
#ifdef OSX
	m_bPreloadDrawn = m_bDrawStateFromPreload = false;
	m_drawState[0] = '\0';
	for ( float *&uniforms : m_floatUniforms )
	{
		free( uniforms );
		uniforms = NULL;
	}
	static const bool bTraceShaderLinks = CommandLine()->FindParm( "-gl_trace_shader_links" ) != 0;
	const double flPairStart = bTraceShaderLinks ? Plat_FloatTime() : 0.0;
	const bool bUseBinaryCache = !workerStages && gGL->m_bHave_GL_ARB_get_program_binary &&
		gGL->glProgramBinary && gGL->glGetProgramBinary &&
		( CommandLine()->FindParm( "-gldisablebinarycache" ) == 0 );
#elif defined(__wasi__)
    // compiled driver binaries belong to the host GPU, not the portable module.
    constexpr bool bUseBinaryCache = false;
#else
	static bool bUseBinaryCache = (CommandLine()->FindParm( "-gldisablebinarycache" ) == 0);
#if defined( __linux__ ) && defined( __i386__ )
	static unsigned char s_ProgramBinary[ 2 * 1024 * 1024 ];
#endif
#endif
	// If using "-gl_time_shader_compiles", keeps track of total cycle count spent on shader compiles.
	CFastTimer shaderCompileTimer;
	if (bTimeShaderCompiles)
	{
		shaderCompileTimer.Start();
	}
	
	m_valid	= false;			// assume failure
	
	bool vpgood = (vp != NULL);
	bool fpgood = (fp != NULL);
	
	if ( !fpgood )
	{
		// fragment side allowed to be "null".
		fp = m_ctx->m_pNullFragmentProgram;
	}

	if ( vpgood && fpgood )
	{
		gGL->glUseProgram( 0 );

		// cache/<driver key>/<vs label hash>/<ps label hash>.bin holds the linked program binary
		char szCacheDir[MAX_PATH];
		char szCacheFile[MAX_PATH];
		if ( bUseBinaryCache )
		{
			V_strncpy( szCacheDir, "cache/", sizeof( szCacheDir ) );
			V_strncat( szCacheDir, gGL->m_szShaderCacheKey, sizeof( szCacheDir ), 25 );
			V_strncat( szCacheDir, "/", sizeof( szCacheDir ), 1 );
			V_strncat( szCacheDir, vp->m_szLabelHash, sizeof( szCacheDir ), 25 );
			V_strncpy( szCacheFile, szCacheDir, sizeof( szCacheFile ) );
			V_strncat( szCacheFile, "/", sizeof( szCacheFile ), 1 );
			V_strncat( szCacheFile, fp->m_szLabelHash, sizeof( szCacheFile ), 25 );
			V_strncat( szCacheFile, ".bin", sizeof( szCacheFile ), 4 );

			FileHandle_t hFile = g_pFullFileSystem->Open( szCacheFile, "rb" );
			if ( hFile )
			{
				int nBinarySize = g_pFullFileSystem->Size( hFile ) - sizeof( gGL->m_ShaderCacheKeyData ) - sizeof( GLenum );
				if ( nBinarySize < 0 )
				{
					g_pFullFileSystem->Close( hFile );
				}
				else
				{
					COpenGLEntryPoints::ShaderCacheKeyData_t key;
					g_pFullFileSystem->Read( &key, sizeof( key ), hFile );
					if ( memcmp( &key, &gGL->m_ShaderCacheKeyData, sizeof( key ) ) != 0 )
					{
						g_pFullFileSystem->Close( hFile );
					}
					else
					{
						GLenum nFormat;
						g_pFullFileSystem->Read( &nFormat, sizeof( nFormat ), hFile );
						g_pFullFileSystem->Read( s_ProgramBinary, nBinarySize, hFile );
						g_pFullFileSystem->Close( hFile );

						gGL->glProgramBinary( (GLuint)m_program, nFormat, s_ProgramBinary, nBinarySize );

						GLint nLinked = 0;
						gGL->glGetProgramiv( (GLuint)m_program, GL_LINK_STATUS, &nLinked );
						if ( nLinked != GL_TRUE )
						{
							GLint nLogLength = 0;
							gGL->glGetProgramiv( (GLuint)m_program, GL_INFO_LOG_LENGTH, &nLogLength );
							if ( nLogLength > 0 )
							{
								GLchar *pLog = (GLchar *)malloc( nLogLength );
								gGL->glGetProgramInfoLog( (GLuint)m_program, nLogLength, NULL, pLog );
								Warning( "!-- ToGL, Program, Link Error: [%s/%s]\n%s\n", vp->m_labelName, fp->m_labelName, pLog );
								if ( Plat_IsInDebugSession() )
									DebuggerBreak();
								free( pLog );
							}
						}
						else
						{
							if (bTimeShaderCompiles)
							{
								shaderCompileTimer.End();
								gShaderLinkTime += shaderCompileTimer.GetDuration();
								gShaderLinkCount++;
							}

							m_bCheckLinkStatus = true;
							m_vertexProg = vp;
							m_fragmentProg = fp;
							return true;
						}
					}
				}
			}
		}

		if ( vp->m_nCentroidMask != fp->m_nCentroidMask )
		{
			Warning( "CGLMShaderPair::SetProgramPair: Centroid masks differ at link time of vertex shader %s and pixel shader %s!\n", 
				vp->m_shaderName, fp->m_shaderName );
		}

#ifdef OSX
		// Apple GL has no program binary cache. Reuse compiled stages when
		// another pair needs the same vertex or fragment shader.

		// Assign both even on failure because the pair cache reports their labels.
		m_vertexProg = vp;
		m_fragmentProg = fp;
		m_bCheckLinkStatus = false;
		GLuint vertexStage, fragmentStage;
		if ( workerStages )
		{
			vertexStage = workerStages[0];
			fragmentStage = workerStages[1];
		}
		else
		{
			GLMShaderDesc *vpDesc = &vp->m_descs[kGLMGLSL];
			GLMShaderDesc *fpDesc = &fp->m_descs[kGLMGLSL];
			if ( !vpDesc->m_object.glsl )
				vpDesc->m_object.glsl = CompileGLSLStage( vp, GL_VERTEX_SHADER );
			if ( !fpDesc->m_object.glsl )
				fpDesc->m_object.glsl = CompileGLSLStage( fp, GL_FRAGMENT_SHADER );
			vertexStage = vpDesc->m_object.glsl;
			fragmentStage = fpDesc->m_object.glsl;
		}
		if ( !vertexStage || !fragmentStage )
			return false;
#else
#line 1205
		GLMShaderDesc *vpDesc = &vp->m_descs[kGLMGLSL];
		GLMShaderDesc *fpDesc = &fp->m_descs[kGLMGLSL];
#line 1253
		// the text is LZSS-compressed by CGLMProgram::Compile when it fits
		unsigned char vpText[ GLM_MAX_COMPRESSED_SHADER_TEXT ];
		unsigned char fpText[ GLM_MAX_COMPRESSED_SHADER_TEXT ];
		const GLchar *pVPText = (const GLchar *)vpText;
		const GLchar *pFPText = (const GLchar *)fpText;
		if ( !s_ShaderTextLZSS.Uncompress( (unsigned char *)vp->m_text, (unsigned char *)pVPText ) )
			pVPText = vp->m_text + vp->m_descs[kGLMGLSL].m_textOffset;
		if ( !s_ShaderTextLZSS.Uncompress( (unsigned char *)fp->m_text, (unsigned char *)pFPText ) )
			pFPText = fp->m_text + fp->m_descs[kGLMGLSL].m_textOffset;

		if ( vpDesc->m_object.glsl )
		{
			gGL->glDeleteShader( (GLuint)vpDesc->m_object.glsl );
			vpDesc->m_object.glsl = 0;
		}
		if ( fpDesc->m_object.glsl )
		{
			gGL->glDeleteShader( (GLuint)fpDesc->m_object.glsl );
			fpDesc->m_object.glsl = 0;
		}

		vpDesc->m_object.glsl = (decltype(vpDesc->m_object.glsl))gGL->glCreateShader( GL_VERTEX_SHADER );
		fpDesc->m_object.glsl = (decltype(fpDesc->m_object.glsl))gGL->glCreateShader( GL_FRAGMENT_SHADER );
		gGL->glShaderSource( (GLuint)vpDesc->m_object.glsl, 1, &pVPText, &vpDesc->m_textLength );
		gGL->glShaderSource( (GLuint)fpDesc->m_object.glsl, 1, &pFPText, &fpDesc->m_textLength );
		gGL->glCompileShader( (GLuint)vpDesc->m_object.glsl );
		gGL->glCompileShader( (GLuint)fpDesc->m_object.glsl );

		GLint nVPCompiled = 0;
		gGL->glGetShaderiv( (GLuint)vpDesc->m_object.glsl, GL_COMPILE_STATUS, &nVPCompiled );
		if ( nVPCompiled != GL_TRUE )
		{
			GLint nLogLength = 0;
			gGL->glGetShaderiv( (GLuint)vpDesc->m_object.glsl, GL_INFO_LOG_LENGTH, &nLogLength );
			if ( nLogLength > 0 )
			{
				GLchar *pLog = (GLchar *)malloc( nLogLength );
				gGL->glGetShaderInfoLog( (GLuint)vpDesc->m_object.glsl, nLogLength, NULL, pLog );
				gGL->glDeleteShader( (GLuint)vpDesc->m_object.glsl );
				vpDesc->m_object.glsl = 0;
				Warning( "!-- ToGL, Vertex Shader, Compile Error: [%s]\n%s\n", vp->m_labelName, pLog );
				if ( Plat_IsInDebugSession() )
					DebuggerBreak();
				free( pLog );
			}
		}

		GLint nFPCompiled = 0;
		gGL->glGetShaderiv( (GLuint)fpDesc->m_object.glsl, GL_COMPILE_STATUS, &nFPCompiled );
		if ( nFPCompiled != GL_TRUE )
		{
			GLint nLogLength = 0;
			gGL->glGetShaderiv( (GLuint)fpDesc->m_object.glsl, GL_INFO_LOG_LENGTH, &nLogLength );
			if ( nLogLength > 0 )
			{
				GLchar *pLog = (GLchar *)malloc( nLogLength );
				gGL->glGetShaderInfoLog( (GLuint)fpDesc->m_object.glsl, nLogLength, NULL, pLog );
				gGL->glDeleteShader( (GLuint)fpDesc->m_object.glsl );
				fpDesc->m_object.glsl = 0;
				Warning( "!-- ToGL, Fragment Shader, Compile Error: [%s]\n%s\n", fp->m_labelName, pLog );
				if ( Plat_IsInDebugSession() )
					DebuggerBreak();
				free( pLog );
			}
		}
#endif

#ifdef OSX
		gGL->glAttachShader( (GLuint)m_program, vertexStage );
		gGL->glAttachShader( (GLuint)m_program, fragmentStage );
#else
#line 1320
		gGL->glAttachShader( (GLuint)m_program, (GLuint)vpDesc->m_object.glsl );
		m_vertexProg = vp;

		gGL->glAttachShader( (GLuint)m_program, (GLuint)fpDesc->m_object.glsl );
		m_fragmentProg = fp;
#endif
	
		// force the locations for input attributes v0-vN to be at locations 0-N
		// use the vertex attrib map to know which slots are live or not... oy!  we don't have that map yet... but it's OK.
		// fallback - just force v0-v15 to land in locations 0-15 as a standard.
		
		for( int i = 0; i < 16; i++ )
		{
			char tmp[16];
			sprintf(tmp, "v%d", i);	// v0 v1 v2 ... et al
				
			gGL->glBindAttribLocation( (GLuint)m_program, i, tmp );
		}

		if (CommandLine()->CheckParm("-dumpallshaders"))
		{
			// Dump all shaders, for debugging.
			FILE* pFile = fopen("shaderdump.txt", "a+");
			if (pFile)
			{
				fprintf(pFile, "--------------VP:%s\n%s\n", vp->m_shaderName, vp->m_text);
				fprintf(pFile, "--------------FP:%s\n%s\n", fp->m_shaderName, fp->m_text);
				fclose(pFile);
			}
		}
			
		// now link
#ifdef OSX
		const double flLinkStart = bTraceShaderLinks ? Plat_FloatTime() : 0.0;
#endif
		gGL->glLinkProgram( (GLuint)m_program );
#ifdef OSX
		if ( bTraceShaderLinks )
		{
			const double flLinkEnd = Plat_FloatTime();
			printf( "GL_LINK %.6f %.3f %.3f %s %d %d %s %d %d\n", flLinkEnd,
				( flLinkEnd - flLinkStart ) * 1000.0, ( flLinkEnd - flPairStart ) * 1000.0,
				vp->m_labelName, vp->m_labelIndex, vp->m_labelCombo,
				fp->m_labelName, fp->m_labelIndex, fp->m_labelCombo );
		}
#endif
		m_bCheckLinkStatus = true;

		if ( bUseBinaryCache )
		{
			GLint nLinked = 0;
			gGL->glGetProgramiv( (GLuint)m_program, GL_LINK_STATUS, &nLinked );
			if ( nLinked != GL_TRUE )
			{
				GLint nLogLength = 0;
				gGL->glGetProgramiv( (GLuint)m_program, GL_INFO_LOG_LENGTH, &nLogLength );
				if ( nLogLength > 0 )
				{
					GLchar *pLog = (GLchar *)malloc( nLogLength );
					gGL->glGetProgramInfoLog( (GLuint)m_program, nLogLength, NULL, pLog );
					Warning( "!-- ToGL, Program, Link Error: [%s/%s]\n%s\n", vp->m_labelName, fp->m_labelName, pLog );
					if ( Plat_IsInDebugSession() )
						DebuggerBreak();
					free( pLog );
				}
			}
			else
			{
				GLint nBinaryLength = 0;
				gGL->glGetProgramiv( (GLuint)m_program, GL_PROGRAM_BINARY_LENGTH, &nBinaryLength );
				if ( nBinaryLength > 0 && nBinaryLength <= (GLint)sizeof( s_ProgramBinary ) )
				{
					GLenum nFormat;
					gGL->glGetProgramBinary( (GLuint)m_program, nBinaryLength, NULL, &nFormat, s_ProgramBinary );

					g_pFullFileSystem->CreateDirHierarchy( szCacheDir );
					FileHandle_t hFile = g_pFullFileSystem->Open( szCacheFile, "wb" );
					if ( hFile )
					{
						g_pFullFileSystem->Write( &gGL->m_ShaderCacheKeyData, sizeof( gGL->m_ShaderCacheKeyData ), hFile );
						g_pFullFileSystem->Write( &nFormat, sizeof( nFormat ), hFile );
						g_pFullFileSystem->Write( s_ProgramBinary, nBinaryLength, hFile );
						g_pFullFileSystem->Close( hFile );
					}
				}
			}
		}

#ifdef OSX
		gGL->glDetachShader( (GLuint)m_program, vertexStage );
		gGL->glDetachShader( (GLuint)m_program, fragmentStage );
#else
#line 1407
		gGL->glDetachShader( (GLuint)m_program, (GLuint)vpDesc->m_object.glsl );
		gGL->glDetachShader( (GLuint)m_program, (GLuint)fpDesc->m_object.glsl );
		// the linked program keeps what it needs; the shader objects are rebuilt from text next time
		gGL->glDeleteShader( (GLuint)vpDesc->m_object.glsl );
		gGL->glDeleteShader( (GLuint)fpDesc->m_object.glsl );
		vpDesc->m_object.glsl = 0;
		fpDesc->m_object.glsl = 0;
#endif
	}
	else
	{
		// fail
		Assert(!"Can't link these programs");
	}

	// Check shader validity at creation time.  This will cause the driver to not be able to
	// multi-thread/defer shader compiles, but it is useful for getting error messages on the
	// shader when it is compiled
	static bool bValidateShaderEarly = (CommandLine()->FindParm( "-gl_validate_shader_early" ) != 0);
	if (bValidateShaderEarly)
	{
		ValidateProgramPair();
	}

	if (bTimeShaderCompiles)
	{
		shaderCompileTimer.End();
		gShaderLinkTime += shaderCompileTimer.GetDuration();
		gShaderLinkCount++;
	}

	return m_valid;
}


bool	CGLMShaderPair::RefreshProgramPair		( void )
{
	// re-link and re-query the uniforms.
	
	// since SetProgramPair knows how to detach previously attached shader objects, just pass the same ones in again.
	CGLMProgram	*vp = m_vertexProg;
	CGLMProgram	*fp = m_fragmentProg;
	
	bool vpgood = (vp!=NULL) && (vp->m_descs[ kGLMGLSL ].m_valid);
	bool fpgood = (fp!=NULL) && (fp->m_descs[ kGLMGLSL ].m_valid);

	if (vpgood && fpgood)
	{
		SetProgramPair( vp, fp );
	}
	else
	{
		DebuggerBreak();
		return false;
	}
	
	return false;
}


//===============================================================================

CGLMShaderPairCache::CGLMShaderPairCache( GLMContext *ctx  )
{
	m_ctx = ctx;
	
	m_mark = 1;
	
	m_rowsLg2 = gl_shaderpair_cacherows_lg2.GetInt();
	if (m_rowsLg2 < 10)
			m_rowsLg2 = 10;
	m_rows = 1<<m_rowsLg2;
	m_rowsMask = m_rows - 1;

	m_waysLg2 = gl_shaderpair_cacheways_lg2.GetInt();
	if (m_waysLg2 < 5)
		m_waysLg2 = 5;
	m_ways = 1<<m_waysLg2;

	m_entryCount = m_rows * m_ways;
	
	uint entryTableSize = m_rows * m_ways * sizeof(CGLMPairCacheEntry);
	m_entries = (CGLMPairCacheEntry*)malloc( entryTableSize );				// array[ m_rows ][ m_ways ]
	memset( m_entries, 0, entryTableSize );
	
	uint evictTableSize = m_rows * sizeof(uint);
	m_evictions = (uint*)malloc( evictTableSize );
	memset (m_evictions, 0, evictTableSize);

#if GL_SHADER_PAIR_CACHE_STATS
	// hit counter table is same size
	m_hits = (uint*)malloc( evictTableSize );
	memset (m_hits, 0, evictTableSize);
#endif
}

CGLMShaderPairCache::~CGLMShaderPairCache( )
{
	if (gl_shaderpair_cachelog.GetInt())
	{
		DumpStats();
	}

	// free all the built pairs
	// free the entry table
	bool purgeResult = this->Purge();
	(void)purgeResult;
	Assert( !purgeResult );
	
	if (m_entries)
	{
		free( m_entries );
		m_entries = NULL;
	}

	if (m_evictions)
	{
		free( m_evictions );
		m_evictions = NULL;
	}

#if GL_SHADER_PAIR_CACHE_STATS
	if (m_hits)
	{
		free( m_hits );
		m_hits = NULL;
	}
#endif
}

// Set this convar internally to build or add to the shader pair cache file (link hints)
// We really only expect this to work on POSIX
static ConVar glm_cacheprograms( "glm_cacheprograms", "0", FCVAR_DEVELOPMENTONLY );

#define PROGRAM_CACHE_FILE "program_cache.cfg"

static void WriteToProgramCache( CGLMShaderPair *pair )
{
	KeyValues *pProgramCache = new KeyValues( "programcache" );
	pProgramCache->LoadFromFile( g_pFullFileSystem, PROGRAM_CACHE_FILE, "MOD" );

	if ( !pProgramCache )
	{
		Warning( "Could not write to program cache file!\n" );
		return;
	}

	// extract values of interest which represent a pair of shaders
	
	char	vprogramName[128];
	int		vprogramStaticIndex = -1;
	int		vprogramDynamicIndex = -1;
	pair->m_vertexProg->GetLabelIndexCombo( vprogramName, sizeof(vprogramName), &vprogramStaticIndex, &vprogramDynamicIndex );

	
	char	pprogramName[128];
	int		pprogramStaticIndex = -1;
	int		pprogramDynamicIndex = -1;
	pair->m_fragmentProg->GetLabelIndexCombo( pprogramName, sizeof(pprogramName), &pprogramStaticIndex, &pprogramDynamicIndex );

	// make up a key - this thing is really a list of tuples, so need not be keyed by anything particular
	KeyValues *pProgramKey = pProgramCache->CreateNewKey();
	Assert( pProgramKey );

	pProgramKey->SetString	( "vs", vprogramName );
	pProgramKey->SetString	( "ps", pprogramName );

	pProgramKey->SetInt		( "vs_static", vprogramStaticIndex );
	pProgramKey->SetInt		( "ps_static", pprogramStaticIndex );

	pProgramKey->SetInt		( "vs_dynamic", vprogramDynamicIndex );
	pProgramKey->SetInt		( "ps_dynamic", pprogramDynamicIndex );

	pProgramCache->SaveToFile( g_pFullFileSystem, PROGRAM_CACHE_FILE, "MOD" );
	pProgramCache->deleteThis();
}

// Calls glUseProgram() as a side effect
#ifdef OSX
void CGLMShaderPair::SeedDrawState( const char *state )
{
	if ( m_drawState[0] && !m_bDrawStateFromPreload )
		return;
	V_strncpy( m_drawState, state, sizeof( m_drawState ) );
	m_bDrawStateFromPreload = true;
}

bool CGLMShaderPairCache::AdoptPreloadedPair( CGLMShaderPair *pair )
{
	CGLMProgram *vp = pair->m_vertexProg;
	CGLMProgram *fp = pair->m_fragmentProg;
	auto *row = HashRowPtr( HashRowIndex( vp, fp, 0 ) );
	int hit, empty, oldest;
	HashRowProbe( row, vp, fp, 0, hit, empty, oldest );
	if ( hit >= 0 || empty < 0 )
	{
		// A render draw or an earlier row may have linked this pair before the
		// worker finished. Keep this row's state on it.
		// Also leave a full row alone: any of its programs may be in use.
		if ( hit >= 0 && pair->m_bDrawStateFromPreload )
			row[hit].m_pair->SeedDrawState( pair->m_drawState );
		delete pair;
		return false;
	}

	pair->m_ctx = m_ctx;
	auto &entry = row[empty];
	entry.m_lastMark = m_mark++;
	entry.m_vertexProg = vp;
	entry.m_fragmentProg = fp;
	entry.m_extraKeyBits = 0;
	entry.m_pair = pair;
	return true;
}
#else
#line 1586
#endif
CGLMShaderPair	*CGLMShaderPairCache::SelectShaderPairInternal( CGLMProgram *vp, CGLMProgram *fp, uint extraKeyBits, int rowIndex )
{
	CGLMShaderPair	*result = NULL;
		
#if GLMDEBUG
	int loglevel = gl_shaderpair_cachelog.GetInt();
#else
	const int loglevel = 0;
#endif

	char vtempname[128];
	int vtempindex = -1; vtempindex;
	int vtempcombo = -1; vtempcombo;

	char ptempname[128];
	int ptempindex = -1; ptempindex;
	int ptempcombo = -1; ptempcombo;
	
	CGLMPairCacheEntry *row = HashRowPtr( rowIndex );
	
	// Re-probe to find the oldest and first unoccupied entry (this func should be very rarely called if the cache is properly configured so re-scanning shouldn't matter).
	int hitway, emptyway, oldestway;
	HashRowProbe( row, vp, fp, extraKeyBits, hitway, emptyway, oldestway );
	Assert( hitway == -1 );

	// we missed.  if there is no empty way, then somebody's getting evicted.
	int destway = -1;
		
	if (emptyway>=0)
	{			
		destway = emptyway;

		if (loglevel >= 2)  // misses logged at level 3 and higher
		{
			printf("\nSSP: miss - row %05d - ", rowIndex );
		}
	}
	else
	{
		// evict the oldest way
		Assert( oldestway >= 0);	// better not come back negative
			
		CGLMPairCacheEntry *evict = row + oldestway;
			
		Assert( evict->m_pair != NULL );
		Assert( evict->m_pair != m_ctx->m_pBoundPair );	// just check
			
		///////////////////////FIXME may need to do a shoot-down if the pair being evicted is currently active in the context
			
		m_evictions[ rowIndex ]++;

		// log eviction if desired
		if (loglevel >= 2)  // misses logged at level 3 and higher
		{
			//evict->m_vertexProg->GetLabelIndexCombo( vtempname, sizeof(vtempname), &vtempindex, &vtempcombo );
			//evict->m_fragmentProg->GetLabelIndexCombo( ptempname, sizeof(ptempname), &ptempindex, &ptempcombo );
			//printf("\nSSP: miss - row %05d - [ %s/%d/%d %s/%d/%d ]'s %d'th eviction - ", rowIndex, vtempname, vtempindex, vtempcombo, ptempname, ptempindex, ptempcombo, m_evictions[ rowIndex ] );

			evict->m_vertexProg->GetComboIndexNameString( vtempname, sizeof(vtempname) );
			evict->m_fragmentProg->GetComboIndexNameString( ptempname, sizeof(ptempname) );				
			printf("\nSSP: miss - row %05d - [ %s + %s ]'s %d'th eviction - ", rowIndex, vtempname, ptempname, m_evictions[ rowIndex ] );
		}

		delete evict->m_pair;	evict->m_pair = NULL;
		memset( evict, 0, sizeof(*evict) );
			
		destway = oldestway;
	}

	// make the new entry
	CGLMPairCacheEntry *newentry = row + destway;
		
	newentry->m_lastMark = m_mark;
	newentry->m_vertexProg = vp;
	newentry->m_fragmentProg = fp;
	newentry->m_extraKeyBits = extraKeyBits;
	newentry->m_pair = new CGLMShaderPair( m_ctx );
	Assert( newentry->m_pair );
	newentry->m_pair->SetProgramPair( vp, fp );

	if (loglevel >= 2)  // say a little bit more
	{
		//newentry->m_vertexProg->GetLabelIndexCombo( vtempname, sizeof(vtempname), &vtempindex, &vtempcombo );
		//newentry->m_fragmentProg->GetLabelIndexCombo( ptempname, sizeof(ptempname), &ptempindex, &ptempcombo );			
		//printf("new [ %s/%d/%d %s/%d/%d ]", vtempname, vtempindex, vtempcombo, ptempname, ptempindex, ptempcombo );

		newentry->m_vertexProg->GetComboIndexNameString( vtempname, sizeof(vtempname) );
		newentry->m_fragmentProg->GetComboIndexNameString( ptempname, sizeof(ptempname) );				
		printf("new [ %s + %s ]", vtempname, ptempname );
	}

	m_mark = m_mark+1;
	if (!m_mark)		// somewhat unlikely this will ever be reached.. but we need to avoid zero as a mark value
	{
		m_mark = 1;
	}

	result = newentry->m_pair;

	if (glm_cacheprograms.GetInt())
	{
		WriteToProgramCache( newentry->m_pair );
	}
		
	return result;
}

void	CGLMShaderPairCache::QueryShaderPair( int index, GLMShaderPairInfo *infoOut )
{
	if ( (index<0) || ( static_cast<uint>(index) >= (m_rows*m_ways) ) )
	{
		// no such location
		memset( infoOut, 0, sizeof(*infoOut) );
		
		infoOut->m_status = -1;
	}
	else
	{
		// locate the entry, and see if an active pair is present.
		// if so, extract info and return with m_status=1.
		// if not, exit with m_status = 0.

		CGLMPairCacheEntry *entry = &m_entries[index];
		
		if (entry->m_pair)
		{
			// live
			// extract values of interest for caller

			entry->m_pair->m_vertexProg->GetLabelIndexCombo		( infoOut->m_vsName, sizeof(infoOut->m_vsName), &infoOut->m_vsStaticIndex, &infoOut->m_vsDynamicIndex );
			entry->m_pair->m_fragmentProg->GetLabelIndexCombo	( infoOut->m_psName, sizeof(infoOut->m_psName), &infoOut->m_psStaticIndex, &infoOut->m_psDynamicIndex );

#ifdef OSX
			V_strncpy( infoOut->m_drawState, entry->m_pair->m_drawState, sizeof( infoOut->m_drawState ) );
			infoOut->m_bDrawStateFromPreload = entry->m_pair->m_bDrawStateFromPreload;
#else
#line 1716
#endif
			infoOut->m_status = 1;
		}
		else
		{
			// not
			memset( infoOut, 0, sizeof(*infoOut) );
			infoOut->m_status = 0;
		}
	}
}

bool CGLMShaderPairCache::PurgePairsWithShader( CGLMProgram *prog )
{
	bool result = false;
	
	// walk all rows*ways
	int limit = m_rows * m_ways;
	for( int i=0; i < limit; i++)
	{
		CGLMPairCacheEntry *entry = &m_entries[i];
		
		if (entry->m_pair)
		{
			//scrub it, if not currently bound, and if the supplied shader matches either stage
			if ( (entry->m_vertexProg==prog) || (entry->m_fragmentProg==prog) )
			{
				// found it, but does it conflict with bound pair ?
				if (entry->m_pair == m_ctx->m_pBoundPair)
				{
					m_ctx->m_pBoundPair = NULL;
					m_ctx->m_bDirtyPrograms = true;
				}
				delete entry->m_pair;
				memset( entry, 0, sizeof(*entry) );
			}
		}
	}
	return result;
}

bool CGLMShaderPairCache::Purge( void )
{
	bool result = false;
	
	// walk all rows*ways
	int limit = m_rows * m_ways;
	for( int i=0; i < limit; i++)
	{
		CGLMPairCacheEntry *entry = &m_entries[i];
		
		if (entry->m_pair)
		{
			//scrub it, unless the pair is the currently bound pair in our parent glm context
			if (entry->m_pair != m_ctx->m_pBoundPair)
			{
				delete entry->m_pair;
				memset( entry, 0, sizeof(*entry) );
			}
			else
			{
				result = true;
			}
		}
	}
	return result;
}
	
void			CGLMShaderPairCache::DumpStats			( void )
{
#if GL_SHADER_PAIR_CACHE_STATS
	printf("\n------------------\npair cache stats");
	int total = 0;
	for( uint row=0; row < m_rows; row++ )
	{
		if ( (m_evictions[row] != 0) || (m_hits[row] != 0) )
		{
			printf("\n row %d : %d evictions, %d hits",row,m_evictions[row], m_hits[row]);
			total += m_evictions[row];
		}
	}
	printf("\n\npair cache evictions: %d\n-----------------------\n",total );
#endif
}
	
	//===============================


