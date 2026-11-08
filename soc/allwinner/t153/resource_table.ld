/*
 * SPDX-FileCopyrightText: Copyright The Zephyr Project Contributors
 * SPDX-License-Identifier: Apache-2.0
 */

SECTION_PROLOGUE(.resource_table,,ALIGN(64))
{
	. = ALIGN(64);
	KEEP(*(.resource_table))
	. = ALIGN(64);
} GROUP_LINK_IN(ROMABLE_REGION)
