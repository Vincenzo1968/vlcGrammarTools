/*
   Copyright (C) 2013-2026 Vincenzo Lo Cicero

   Author: Vincenzo Lo Cicero.
   e-mail: vincenzolocicero68@gmail.com

   This file is part of vlcGrammarTools.

   vlcGrammarTools is free software: you can redistribute it and/or modify
   it under the terms of the GNU General Public License as published by
   the Free Software Foundation, either version 3 of the License, or
   (at your option) any later version.

   vlcGrammarTools is distributed in the hope that it will be useful,
   but WITHOUT ANY WARRANTY; without even the implied warranty of
   MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
   GNU General Public License for more details.

   You should have received a copy of the GNU General Public License
   along with vlcGrammarTools.  If not, see <http://www.gnu.org/licenses/>.
*/

#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include "strbuf.h"

static int StrBufReserve(StrBuf *sb, size_t n);

void StrBufInit(StrBuf *sb)
{
	sb->data = NULL;
	sb->len = 0;
	sb->cap = 0;
	sb->failed = 0;
}

/* Makes room for n more characters plus the terminator */
static int StrBufReserve(StrBuf *sb, size_t n)
{
	if ( n > SIZE_MAX - sb->len - 1 )
		return 0;

	size_t needed = sb->len + n + 1;
	if ( needed <= sb->cap )
		return 1;

	size_t newCap = (sb->cap > 0) ? sb->cap : 256;
	while ( newCap < needed )
	{
		if ( newCap > SIZE_MAX / 2 )
		{
			newCap = needed;
			break;
		}
		newCap *= 2;
	}

	char *tmp = (char *)realloc(sb->data, newCap);
	if ( !tmp )
		return 0;

	sb->data = tmp;
	sb->cap = newCap;
	return 1;
}

void StrBufAppendN(StrBuf *sb, const char *s, size_t n)
{
	if ( sb->failed )
		return;

	if ( !StrBufReserve(sb, n) )
	{
		sb->failed = 1;
		return;
	}

	if ( n > 0 )
		memcpy(sb->data + sb->len, s, n);
	sb->len += n;
	sb->data[sb->len] = '\0';
}

void StrBufAppend(StrBuf *sb, const char *s)
{
	StrBufAppendN(sb, s, strlen(s));
}

char *StrBufDetach(StrBuf *sb)
{
	/* An empty buffer must still yield a valid empty string */
	StrBufAppendN(sb, "", 0);

	char *result = sb->data;
	if ( sb->failed )
	{
		free(result);
		result = NULL;
	}

	StrBufInit(sb);
	return result;
}
