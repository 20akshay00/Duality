/* Copyright (c) 2024 Julian Benda
 *
 * This file is part of inkCPP which is released under MIT license.
 * See file LICENSE.txt or go to
 * https://github.com/JBenda/inkcpp for full license details.
 */
#pragma once

// duality: every program but dlstory (the PC tool that compiles a story, which uses the STL) builds
// inkcpp as the ROM does: C strings, no exceptions, no RTTI. Set here, not on the command line, so
// every file that includes an inkcpp header sees the same classes.
#ifndef DUALITY_INK_COMPILER
#	define INKCPP_BUILD_CLIB
#	define INKCPP_NO_EXCEPTIONS
#	define INKCPP_NO_RTTI
#endif

// The UE build process will define INKCPP_API
#ifdef INKCPP_API
#	define INK_ENABLE_UNREAL
#	define INKCPP_NO_RTTI
#	define INKCPP_NO_EXCEPTIONS
#elif defined(INKCPP_BUILD_CLIB)
#	ifndef INKCPP_NO_STD
#		define INK_ENABLE_CSTD
#	endif
#else
#	ifndef INKCPP_NO_STD
#		define INK_ENABLE_STL
#		define INK_ENABLE_CSTD
#	endif
#endif

#ifndef INKCPP_NO_RTTI
#	define INK_ENABLE_RTTI
#endif

#ifndef INKCPP_NO_EXCEPTIONS
#	define INK_ENABLE_EXCEPTIONS
#endif

// Only turn on if you have json.hpp and you want to use it with the compiler
// #define INK_EXPOSE_JSON
/**
 * set limitations which are required to minimize heap allocations.
 * if required you can set them to -x then, the system will use dynamic
 * allocation for this type, with an initial size of x.
 */
// duality: the limits are settings a game can change (DEFINES in its Makefile, e.g.
// -DDL_INK_CHOICES=24). Positive values are fixed storage, made when a story's globals and runner are
// created and never grown; a story that needs more stops on the crash screen. The defaults are
// measured (third_party/inkcpp/README.md, "Limits"). A negative value -N grows on the heap from N.
#ifndef DL_INK_STRING_BYTES
#	define DL_INK_STRING_BYTES 2048
#endif
#ifndef DL_INK_GLOBAL_VARIABLES
#	define DL_INK_GLOBAL_VARIABLES 128
#endif
#ifndef DL_INK_VARIABLE_OBSERVERS
#	define DL_INK_VARIABLE_OBSERVERS 8
#endif
#ifndef DL_INK_THREAD_DEPTH
#	define DL_INK_THREAD_DEPTH 8
#endif
#ifndef DL_INK_EVAL_STACK
#	define DL_INK_EVAL_STACK 64
#endif
#ifndef DL_INK_CONTAINER_DEPTH
#	define DL_INK_CONTAINER_DEPTH 16
#endif
#ifndef DL_INK_EDITABLE_LISTS
#	define DL_INK_EDITABLE_LISTS 8
#endif
#ifndef DL_INK_ACTIVE_TAGS
#	define DL_INK_ACTIVE_TAGS 16
#endif
#ifndef DL_INK_RUNTIME_STACK
#	define DL_INK_RUNTIME_STACK 256
#endif
#ifndef DL_INK_REFERENCE_STACK
#	define DL_INK_REFERENCE_STACK 256
#endif
#ifndef DL_INK_OUTPUT_SIZE
#	define DL_INK_OUTPUT_SIZE 128
#endif
#ifndef DL_INK_STRINGS
#	define DL_INK_STRINGS 64
#endif
#ifndef DL_INK_CHOICES
#	define DL_INK_CHOICES 16
#endif
#ifndef DL_INK_LIST_TYPES
#	define DL_INK_LIST_TYPES 16
#endif
#ifndef DL_INK_LIST_FLAGS
#	define DL_INK_LIST_FLAGS 128
#endif
#ifndef DL_INK_LISTS
#	define DL_INK_LISTS 64
#endif
namespace ink::config
{
/** amount of global variables in the script. */
constexpr int limitGlobalVariables         = DL_INK_GLOBAL_VARIABLES;
/** amount of simustanly registerd variable observers. */
constexpr int limitGlobalVariableObservers = DL_INK_VARIABLE_OBSERVERS;
/** maximum amount of tunnel/choice inception. */
constexpr int limitThreadDepth             = DL_INK_THREAD_DEPTH;
/** maximum size of the evaluation stack.
 * Each operation inside an expression needs at least 3 slots.
 * Also string building for choices with @c [] syntax will use the stack.
 */
constexpr int limitEvalStackDepth          = DL_INK_EVAL_STACK;
/** maximum number of cascaded nodes.
 * beside stitches and knots, choices are also containers.
 */
constexpr int limitContainerDepth          = DL_INK_CONTAINER_DEPTH;
/** number of lists which can be accessed with get_var
 *  before the story must continue
 * @attention list vars are only valid until the story continuous!
 */
constexpr int limitEditableLists           = DL_INK_EDITABLE_LISTS;
/** number of simultaneous active tags. */
constexpr int limitActiveTags              = DL_INK_ACTIVE_TAGS;
/** temporary variables and call stack. */
constexpr int limitRuntimeStack            = DL_INK_RUNTIME_STACK;
/** references and call stack. */
constexpr int limitReferenceStack          = DL_INK_REFERENCE_STACK;
/** max number of elements in one output (a string is one element). */
constexpr int limitOutputSize              = DL_INK_OUTPUT_SIZE;
/** maximum number of text fragments between choices. */
constexpr int limitStringTable             = DL_INK_STRINGS;
/** max number of choices per choice. */
constexpr int maxChoices                   = DL_INK_CHOICES;
/** max number of list types, and there total amount of flags. */
constexpr int maxListTypes                 = DL_INK_LIST_TYPES;
/** maximum number of defined list flags. */
constexpr int maxFlags                     = DL_INK_LIST_FLAGS;
/** number of max initialized lists. */
constexpr int maxLists                     = DL_INK_LISTS;
/** duality: bytes of the fixed block run-time strings live in (inkcpp/string_block.h). */
constexpr int limitStringBytes             = DL_INK_STRING_BYTES;
/** max number of arguments for external functions (dynamic not possible). */
constexpr int maxArrayCallArity            = 10;

/** Staistiac data for different game elements.
 * use this to set you config settings appropriate to your scenario or just to get some insight.
 */
namespace statistics
{
	/** Statistic data for an container data type. */
	struct container {
		int capacity; /**< current capacity of the container. This does typicall only inceares over the
		                 runtime. */
		int size;     /**< current size aka activly used elements inside the container. */
	};

	/** Statistics for managed lists, including static and dynamic enties. */
	struct list_table {
		container editable_lists; /**< based on @ref ink::config::limitEditableLists */
		container list_types;     /**< based on @ref ink::config::maxListTypes */
		container flags;          /**< based on @ref ink::config::maxFlags */
		container lists;          /**< based on @ref ink::config::maxLists */
	};

	/** Statistiacs to managed strings, which are build at runtime. */
	struct string_table {
		container string_refs; /**< based on @ref limitStringTable */
		container bytes;       /**< duality: bytes in use in the string block, @ref limitStringBytes */
		int       peak_bytes;  /**< duality: the most bytes in use since the block was made */
	};

	/** Stastics for state managed for one runtime. */
	struct global {
		container  variables;           /**< based on @ref ink::config::limitGlobalVariables */
		container  variables_observers; /**< based on @ref ink::config::limitGlobalVariableObservers */
		list_table lists;               /**< Staistics for all lists associated with this runtime. */
		string_table strings;           /**< Staistics for all strings associtade with this runtime. */
	};

	/** Stastics for state managed for one thread inside a runtime. */
	struct runner {
		container threads;           /**< based on @ref ink::config::limitThreadDepth */
		container evaluation_stack;  /**< based on @ref ink::config::limitEvalStackDepth */
		container container_stack;   /**< based on @ref ink::config::limitContainerDepth */
		container active_tags;       /**< based on @ref ink::config::limitActiveTags */
		container runtime_stack;     /**< based on @ref ink::config::limitContainerDepth  */
		container runtime_ref_stack; /**< based on @ref ink::config::limitReferenceStack */
		container output;            /**< based on @ref ink::config::limitOutputSize */
		container choices;           /**< based on @ref ink::config::limitContainerDepth */
	};
} // namespace statistics
} // namespace ink::config
