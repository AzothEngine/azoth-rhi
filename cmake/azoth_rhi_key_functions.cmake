# Copyright (c) 2026 Ian Pike.
# SPDX-License-Identifier: LicenseRef-Azoth-Public-1.0 OR LicenseRef-Azoth-Commercial
#
# Licensed under the Azoth Public License, Version 1.0 (the "License"). You may
# not use this file except in compliance with the License. You may obtain a copy
# of the License in LICENSES/LicenseRef-Azoth-Public-1.0.txt or in a LICENSE
# file at the root of the repository or package that contains this file.
#
# Unless a Commercial License covers it, copying, modifying, distributing,
# deploying, installing, or running this file, or Training an AI System on it,
# with notice of the License accepts the License as its Section 8 provides. The
# License allows noncommercial use only, requires everything built from this
# file, including trained models and their weights, to be shared under the
# License with its source, and forbids Military Use and License Washing. Text
# and data mining of this file is reserved under Section 11.5 of the License.
#
# This file is provided "AS IS", WITHOUT WARRANTY OF ANY KIND. See the License
# for the terms governing it.
#
# Commercial licensing: ianpike98cs@gmail.com.

# The key function probe only guards the classes it names. Every polymorphic class in a public header must be one.

cmake_minimum_required(VERSION 4.3)

foreach(_required AZOTH_RHI_INCLUDE_DIR AZOTH_RHI_TESTS_DIR)
    if(NOT DEFINED ${_required})
        message(FATAL_ERROR "azoth_rhi_key_functions: pass -D${_required}=<path>.")
    endif()
endforeach()

if(NOT DEFINED AZOTH_RHI_KEY_FUNCTION_PROBE)
    set(AZOTH_RHI_KEY_FUNCTION_PROBE "${AZOTH_RHI_TESTS_DIR}/key_function_probe.cpp")
endif()

if(NOT EXISTS "${AZOTH_RHI_KEY_FUNCTION_PROBE}")
    message(FATAL_ERROR "AzothRHI key function contract: the probe ${AZOTH_RHI_KEY_FUNCTION_PROBE} does not exist.")
endif()

file(GLOB_RECURSE _headers "${AZOTH_RHI_INCLUDE_DIR}/*.hpp")
if(NOT _headers)
    message(FATAL_ERROR "AzothRHI key function contract: ${AZOTH_RHI_INCLUDE_DIR} matched no headers, so it is not being checked.")
endif()

# Semicolons and brackets would break the list of lines. They become markers first.
function(_azoth_code_lines path out)
    file(READ "${path}" _text)
    string(REPLACE ";" "@SEMI@" _text "${_text}")
    string(REPLACE "[" "@LB@" _text "${_text}")
    string(REPLACE "]" "@RB@" _text "${_text}")
    string(REPLACE "\\" "@BS@" _text "${_text}")
    string(REPLACE "\t" " " _text "${_text}")
    string(REPLACE "\n" ";" _lines "${_text}")
    set(${out} "${_lines}" PARENT_SCOPE)
endfunction()

function(_azoth_count text needle out)
    string(LENGTH "${text}" _full)
    string(REPLACE "${needle}" "" _rest "${text}")
    string(LENGTH "${_rest}" _left)
    math(EXPR _count "${_full} - ${_left}")
    set(${out} ${_count} PARENT_SCOPE)
endfunction()

# The declared name follows class or struct after any macros and attributes.
function(_azoth_head_name tokens out)
    set(${out} "" PARENT_SCOPE)
    list(REMOVE_AT tokens 0)
    foreach(_token IN LISTS tokens)
        string(TOUPPER "${_token}" _upper)
        string(FIND "${_token}" "@LB@" _attribute)
        if(_token STREQUAL "" OR _token STREQUAL _upper OR _attribute EQUAL 0)
            continue()
        endif()

        foreach(_stop "{" "<" "@SEMI@")
            string(FIND "${_token}" "${_stop}" _at)
            if(_at GREATER_EQUAL 0)
                string(SUBSTRING "${_token}" 0 ${_at} _token)
            endif()
        endforeach()

        string(LENGTH "${_token}" _length)
        if(_length GREATER 1)
            math(EXPR _last "${_length} - 1")
            string(SUBSTRING "${_token}" ${_last} 1 _tail)
            math(EXPR _before "${_length} - 2")
            string(SUBSTRING "${_token}" ${_before} 1 _previous)
            if(_tail STREQUAL ":" AND NOT _previous STREQUAL ":")
                string(SUBSTRING "${_token}" 0 ${_last} _token)
            endif()
        endif()

        set(${out} "${_token}" PARENT_SCOPE)
        return()
    endforeach()
endfunction()

# Scopes are kind:name entries. A class inside a template or a function body is left out.
function(_azoth_scope_name stack out)
    set(${out} "" PARENT_SCOPE)
    set(_parts)
    set(_classes 0)
    foreach(_scope IN LISTS stack)
        string(FIND "${_scope}" ":" _colon)
        string(SUBSTRING "${_scope}" 0 ${_colon} _kind)
        math(EXPR _start "${_colon} + 1")
        string(SUBSTRING "${_scope}" ${_start} -1 _name)
        if(_kind STREQUAL "other" OR _kind STREQUAL "template")
            return()
        endif()

        if(_kind STREQUAL "class")
            math(EXPR _classes "${_classes} + 1")
        endif()

        if(NOT _name STREQUAL "")
            list(APPEND _parts "${_name}")
        endif()
    endforeach()

    if(_classes GREATER 0)
        list(JOIN _parts "::" _joined)
        set(${out} "${_joined}" PARENT_SCOPE)
    endif()
endfunction()

function(_azoth_polymorphic_classes header out)
    _azoth_code_lines("${header}" _lines)
    set(_stack)
    set(_found)
    set(_pending "")
    set(_template FALSE)
    set(_in_block FALSE)

    foreach(_line IN LISTS _lines)
        set(_code "${_line}")
        if(_in_block)
            string(FIND "${_code}" "*/" _end)
            if(_end EQUAL -1)
                continue()
            endif()

            math(EXPR _end "${_end} + 2")
            string(SUBSTRING "${_code}" ${_end} -1 _code)
            set(_in_block FALSE)
        endif()

        string(FIND "${_code}" "//" _comment)
        if(_comment GREATER_EQUAL 0)
            string(SUBSTRING "${_code}" 0 ${_comment} _code)
        endif()

        string(FIND "${_code}" "/*" _open_comment)
        if(_open_comment GREATER_EQUAL 0)
            string(SUBSTRING "${_code}" ${_open_comment} -1 _rest)
            string(SUBSTRING "${_code}" 0 ${_open_comment} _code)
            string(FIND "${_rest}" "*/" _end)
            if(_end EQUAL -1)
                set(_in_block TRUE)
            endif()
        endif()

        string(STRIP "${_code}" _code)
        if(_code STREQUAL "")
            continue()
        endif()

        string(SUBSTRING "${_code}" 0 1 _first_char)
        if(_first_char STREQUAL "#")
            continue()
        endif()

        string(REPLACE " " ";" _tokens "${_code}")
        list(GET _tokens 0 _first)

        # A member declared virtual or override makes the innermost class polymorphic.
        foreach(_token IN LISTS _tokens)
            string(REPLACE "@SEMI@" "" _token "${_token}")
            string(REPLACE "{" "" _token "${_token}")
            if(_token STREQUAL "virtual" OR _token STREQUAL "override")
                list(LENGTH _stack _depth)
                if(_depth GREATER 0)
                    list(GET _stack -1 _top)
                    string(FIND "${_top}" "class:" _is_class)
                    if(_is_class EQUAL 0)
                        _azoth_scope_name("${_stack}" _name)
                        if(NOT _name STREQUAL "")
                            list(APPEND _found "${_name}")
                        endif()
                    endif()
                endif()
                break()
            endif()
        endforeach()

        _azoth_count("${_code}" "{" _opens)
        _azoth_count("${_code}" "}" _closes)
        string(FIND "${_code}" "@SEMI@" _semi)

        if(_first STREQUAL "template")
            set(_template TRUE)
        elseif(_first STREQUAL "class" OR _first STREQUAL "struct")
            if(_opens GREATER 0 OR _semi EQUAL -1)
                _azoth_head_name("${_tokens}" _head)
                if(_template)
                    set(_pending "template:${_head}")
                else()
                    set(_pending "class:${_head}")
                endif()
            endif()
            set(_template FALSE)
        elseif(_first STREQUAL "namespace" OR _first STREQUAL "inline")
            list(FIND _tokens "namespace" _keyword)
            math(EXPR _next "${_keyword} + 1")
            list(LENGTH _tokens _count)
            set(_namespace "")
            if(_next LESS _count)
                list(GET _tokens ${_next} _namespace)
                string(REPLACE "{" "" _namespace "${_namespace}")
            endif()
            set(_pending "namespace:${_namespace}")
        elseif(_opens GREATER 0 OR _semi GREATER_EQUAL 0)
            set(_template FALSE)
        endif()

        if(_opens EQUAL 0 AND _semi GREATER_EQUAL 0)
            set(_pending "")
        endif()

        set(_order opens closes)
        if(_first_char STREQUAL "}")
            set(_order closes opens)
        endif()

        foreach(_step IN LISTS _order)
            if(_step STREQUAL "opens")
                set(_left ${_opens})
                while(_left GREATER 0)
                    if(NOT _pending STREQUAL "")
                        list(APPEND _stack "${_pending}")
                        set(_pending "")
                    else()
                        list(APPEND _stack "other:")
                    endif()
                    math(EXPR _left "${_left} - 1")
                endwhile()
            else()
                set(_left ${_closes})
                list(LENGTH _stack _depth)
                while(_left GREATER 0 AND _depth GREATER 0)
                    list(REMOVE_AT _stack -1)
                    math(EXPR _left "${_left} - 1")
                    math(EXPR _depth "${_depth} - 1")
                endwhile()
            endif()
        endforeach()
    endforeach()

    list(REMOVE_DUPLICATES _found)
    set(${out} "${_found}" PARENT_SCOPE)
endfunction()

file(READ "${AZOTH_RHI_KEY_FUNCTION_PROBE}" _probe)
string(REPLACE " " "" _probe "${_probe}")

set(_classes 0)
set(_violations)
foreach(_header IN LISTS _headers)
    _azoth_polymorphic_classes("${_header}" _polymorphic)
    foreach(_class IN LISTS _polymorphic)
        math(EXPR _classes "${_classes} + 1")
        string(FIND "${_probe}" "typeid(${_class})" _named)
        if(_named EQUAL -1)
            list(APPEND _violations "  ${_class}\n      ${_header}")
        endif()
    endforeach()
endforeach()

if(_violations)
    list(JOIN _violations "\n" _report)
    message(FATAL_ERROR
            "AzothRHI: polymorphic classes missing from ${AZOTH_RHI_KEY_FUNCTION_PROBE}. Add typeid(<class>):\n${_report}")
endif()

message(STATUS "AzothRHI: ${_classes} polymorphic classes covered")
