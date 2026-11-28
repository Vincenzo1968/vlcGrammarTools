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

#ifndef STRBUF_H
#define STRBUF_H

#include <stddef.h>

/*
 * Growable string buffer.
 *
 * Memory errors are "sticky": after a failed append the following ones do
 * nothing and StrBufDetach() returns NULL, so a single check at the end is
 * enough.
 */
typedef struct tagStrBuf
{
	char *data;
	size_t len;
	size_t cap;
	int failed;
} StrBuf;

void StrBufInit(StrBuf *sb);

/* Appends the first n characters of s */
void StrBufAppendN(StrBuf *sb, const char *s, size_t n);

/* Appends the null-terminated string s */
void StrBufAppend(StrBuf *sb, const char *s);

/*
 * Returns the built string (possibly empty), which the caller must free(),
 * or NULL if any append failed. The buffer is reset and can be reused.
 */
char *StrBufDetach(StrBuf *sb);

#endif /* STRBUF_H */
