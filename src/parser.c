/*
   Copyright (C) 2013 Vincenzo Lo Cicero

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
#define _POSIX_C_SOURCE 200809L
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include "parser.h"
#include "symtab.h"
#include "ast.h"

int InitParser(ParserParams *pp)
{
	int x;

	if ( !InitScanner(&(pp->myToken), &(pp->sp)) )
		return 0;

	pp->numErrors = 0;
	pp->numWarnings = 0;
	pp->pTables = NULL;

	pp->stackCap = 512;
	pp->stack = (int *)malloc(sizeof(int) * (size_t)pp->stackCap);
	if ( !pp->stack )
	{
		fprintf(stderr, "Insufficient memory to allocate parser stack!\n");
		return 0;
	}
	pp->top = -1;

	pp->pHT = (HashTable **)malloc(sizeof(HashTable *) * HT_SIZE);
	if ( !pp->pHT )
	{
		free(pp->stack);
		pp->stack = NULL;
		pp->stackCap = 0;
		fprintf(stderr, "Insufficient memory to allocate HashTable!\n");
		return 0;
	}
	for ( x = 0; x < HT_SIZE; x++ )
		pp->pHT[x] = NULL;

	return 1;
}

void FreeParser(ParserParams *pp)
{
	int x;

	FreeScanner(&(pp->sp));

	free(pp->stack);
	pp->stack = NULL;
	pp->stackCap = 0;

	if ( pp->pHT )
	{
		for ( x = 0; x < HT_SIZE; x++ )
			htFree(pp->pHT[x]);
		free(pp->pHT);
		pp->pHT = NULL;
	}
}

static int EnsureStackSpace(ParserParams *pp)
{
	if ( pp->top + 1 < pp->stackCap )
		return 1;
	if ( pp->stackCap > INT32_MAX / 2 )
		return 0;
	int newCap = pp->stackCap * 2;
	int *tmp = (int *)realloc(pp->stack, sizeof(int) * (size_t)newCap);
	if ( !tmp )
	{
		fprintf(stderr, "Insufficient memory to grow parser symbol stack!\n");
		return 0;
	}
	pp->stack = tmp;
	pp->stackCap = newCap;
	return 1;
}

static int AppendDynStr(char **pBuf, size_t *pLen, size_t *pCap, const char *s, size_t sLen)
{
	if ( sLen > SIZE_MAX - *pLen - 1 )
		return 0;
	size_t needed = *pLen + sLen + 1;
	if ( needed > *pCap )
	{
		size_t newCap = (*pCap > 0) ? *pCap : 256;
		while ( newCap < needed )
		{
			if ( newCap > SIZE_MAX / 2 ) { newCap = needed; break; }
			newCap *= 2;
		}
		char *tmp = (char *)realloc(*pBuf, newCap);
		if ( !tmp )
			return 0;
		*pBuf = tmp;
		*pCap = newCap;
	}
	memcpy(*pBuf + *pLen, s, sLen);
	*pLen += sLen;
	(*pBuf)[*pLen] = '\0';
	return 1;
}

static char *BuildCanonicalProdKey(const ParserParams *pp)
{
	size_t cap = 256, len = 0;
	char *key = (char *)malloc(cap);
	if ( !key ) return NULL;
	key[0] = '\0';

	char tok[32];
	int n = snprintf(tok, sizeof(tok), "N%d", pp->stack[0] - 10000);
	if ( n < 0 || !AppendDynStr(&key, &len, &cap, tok, (size_t)n) )
	{
		free(key);
		return NULL;
	}

	for ( int x = 1; x <= pp->top; x++ )
	{
		int id = pp->stack[x];
		if ( id >= 10000 )
			n = snprintf(tok, sizeof(tok), ":N%d", id - 10000);
		else
			n = snprintf(tok, sizeof(tok), ":T%d", id);
		if ( n < 0 || !AppendDynStr(&key, &len, &cap, tok, (size_t)n) )
		{
			free(key);
			return NULL;
		}
	}
	return key;
}

static char *BuildReadableProd(const ParserParams *pp)
{
	size_t cap = 256, len = 0;
	char *str = (char *)malloc(cap);
	if ( !str ) return NULL;
	str[0] = '\0';

	const char *lhs = pp->pTables->aNonTerminals[pp->stack[0] - 10000].strLexeme;
	if ( !AppendDynStr(&str, &len, &cap, lhs, strlen(lhs)) ||
	     !AppendDynStr(&str, &len, &cap, " -> ", 4) )
	{
		free(str);
		return NULL;
	}

	for ( int x = 1; x <= pp->top; x++ )
	{
		int id = pp->stack[x];
		const char *lex = (id >= 10000)
			? pp->pTables->aNonTerminals[id - 10000].strLexeme
			: pp->pTables->aTerminals[id].strLexeme;
		if ( !AppendDynStr(&str, &len, &cap, lex, strlen(lex)) ||
		     !AppendDynStr(&str, &len, &cap, " ", 1) )
		{
			free(str);
			return NULL;
		}
	}
	return str;
}

int FindOrInsertSymbol(char *lexeme, int type, ParserParams *pp)
{
	int x;

	if ( type == T_TERMINAL )
	{
		x = 0;
		while ( x < pp->pTables->countTerminals )
		{
			if ( strcmp(lexeme, pp->pTables->aTerminals[x].strLexeme) == 0 )
				return x;
			x++;
		}
		if ( x >= pp->pTables->countTempTerminals )
		{
			int newCap = pp->pTables->countTempTerminals + 21;
			Symbol *tmp = (Symbol *)realloc(pp->pTables->aTerminals, sizeof(Symbol) * (size_t)newCap);
			if ( !tmp )
			{
				fprintf(stderr, "Insufficient memory to reallocate the terminals array!\n");
				return -1;
			}
			pp->pTables->aTerminals = tmp;
			pp->pTables->countTempTerminals = newCap;
		}
		pp->pTables->aTerminals[x].bNullable = 0;
		pp->pTables->aTerminals[x].id = x;
		pp->pTables->aTerminals[x].Type = T_TERMINAL;
		pp->pTables->aTerminals[x].pFirstSet = NULL;
		pp->pTables->aTerminals[x].pFollowSet = NULL;
		pp->pTables->aTerminals[x].strLexeme = (char *)malloc(strlen(lexeme) + 1);
		if ( pp->pTables->aTerminals[x].strLexeme != NULL )
			strcpy(pp->pTables->aTerminals[x].strLexeme, lexeme);
		else
		{
			fprintf(stderr, "Insufficient memory to allocate aTerminals[%d].strLexeme\n", x);
			return -1;
		}

		pp->pTables->countTerminals++;
	}
	else
	{
		x = 0;
		while ( x < pp->pTables->countNonTerminals )
		{
			if ( strcmp(lexeme, pp->pTables->aNonTerminals[x].strLexeme) == 0 )
				return x;
			x++;
		}
		if ( x >= pp->pTables->countTempNonTerminals )
		{
			int newCap = pp->pTables->countTempNonTerminals + 21;
			Symbol *tmp = (Symbol *)realloc(pp->pTables->aNonTerminals, sizeof(Symbol) * (size_t)newCap);
			if ( !tmp )
			{
				fprintf(stderr, "Insufficient memory to reallocate non-terminal arrays!\n");
				return -1;
			}
			pp->pTables->aNonTerminals = tmp;
			pp->pTables->countTempNonTerminals = newCap;
		}
		pp->pTables->aNonTerminals[x].bNullable = 0;
		pp->pTables->aNonTerminals[x].id = x;
		pp->pTables->aNonTerminals[x].Type = T_NONTERMINAL;
		pp->pTables->aNonTerminals[x].pFirstSet = NULL;
		pp->pTables->aNonTerminals[x].pFollowSet = NULL;
		pp->pTables->aNonTerminals[x].strLexeme = (char *)malloc(strlen(lexeme) + 1);
		if ( pp->pTables->aNonTerminals[x].strLexeme != NULL )
			strcpy(pp->pTables->aNonTerminals[x].strLexeme, lexeme);
		else
		{
			fprintf(stderr, "Insufficient memory to allocate aNonTerminals[%d].strLexeme\n", x);
			return -1;
		}

		pp->pTables->countNonTerminals++;
	}

	return x;
}

void Panic(ParserParams *pp)
{
	pp->numErrors++;
	pp->top = -1;

	while ( pp->myToken.Type != T_SEMICOLON && pp->myToken.Type != T_EOF )
		GetNextToken(&(pp->myToken), &(pp->sp));

	if ( pp->myToken.Type == T_SEMICOLON )
		GetNextToken(&(pp->myToken), &(pp->sp));
}

int Parse(char *szFileName, Tables *pTables)
{
	int ret;
	ParserParams myParserParams;
	memset(&myParserParams, 0, sizeof(ParserParams));

	if ( !InitParser(&myParserParams) )
		return 0;

	if ( !ReadFile(szFileName, &(myParserParams.sp)) )
	{
		free(myParserParams.myToken.strAction);
		myParserParams.myToken.strAction = NULL;
		FreeParser(&myParserParams);
		return 0;
	}

	GetNextToken(&(myParserParams.myToken), &(myParserParams.sp));
	myParserParams.pTables = pTables;

	if ( myParserParams.myToken.Type == T_PROLOGUE )
	{
		if ( !pTables->bIgnoreActions && myParserParams.myToken.strAction )
			pTables->strPrologue = strdup(myParserParams.myToken.strAction);
		GetNextToken(&(myParserParams.myToken), &(myParserParams.sp));
	}
	if ( myParserParams.myToken.Type == T_PERCENT_PERCENT )
		GetNextToken(&(myParserParams.myToken), &(myParserParams.sp));

	while ( myParserParams.myToken.Type != T_EOF )
	{
		if ( myParserParams.myToken.Type == T_PERCENT_PERCENT )
		{
			if ( !pTables->bIgnoreActions )
				pTables->strEpilogue = strdup(myParserParams.sp.szInput + myParserParams.sp.pos);
			break;
		}
		ret = prods_list(&myParserParams);
		if ( !ret )
			Panic(&myParserParams);
	}

	if ( !myParserParams.numErrors && pTables->countProds > 0 )
	{
		for ( int nt = 0; nt < pTables->countNonTerminals; nt++ )
		{
			int defined = 0;
			for ( int pr = 0; pr < pTables->countProds; pr++ )
			{
				if ( pTables->aProds[pr].aSymbols[0].id == nt )
				{
					defined = 1;
					break;
				}
			}
			if ( !defined )
			{
				fprintf(stderr, "Error: Non-terminal '%s' is used in RHS but never defined.\n",
				        pTables->aNonTerminals[nt].strLexeme);
				myParserParams.numErrors++;
			}
		}
	}

	ret = myParserParams.numErrors ? 0 : 1;

	if ( myParserParams.numErrors || myParserParams.numWarnings )
		fprintf(stderr, "Errors: %d\nWarnings: %d\n", myParserParams.numErrors, myParserParams.numWarnings);

	free(myParserParams.myToken.strAction);
	myParserParams.myToken.strAction = NULL;
	FreeParser(&myParserParams);

	return ret;
}

int match(TokenTypeEnum ExpectedToken, ParserParams *pp)
{
	if ( pp->myToken.Type == ExpectedToken )
	{
		if ( pp->myToken.Type == T_TERMINAL )
			FindOrInsertSymbol(pp->myToken.szValue, T_TERMINAL, pp);
		else if ( pp->myToken.Type == T_NONTERMINAL )
			FindOrInsertSymbol(pp->myToken.szValue, T_NONTERMINAL, pp);

		GetNextToken(&(pp->myToken), &(pp->sp));
		return 1;
	}

	return 0;
}

int prods_list(ParserParams *pp)
{
	if ( pp->myToken.Type != T_NONTERMINAL )
	{
		fprintf(stderr, "Syntax error (Line %d Column %d): expected non-terminal on LHS of rule, found '%s'.\n",
		        pp->myToken.line,
		        pp->myToken.column,
		        pp->myToken.szValue);
		return 0;
	}

	while ( pp->myToken.Type == T_NONTERMINAL )
	{
		if ( !prod(pp) )
			return 0;
	}

	return 1;
}

int prod(ParserParams *pp)
{
	int id;

	if ( !pp->numErrors )
	{
		if ( pp->myToken.Type == T_NONTERMINAL )
		{
			id = FindOrInsertSymbol(pp->myToken.szValue, T_NONTERMINAL, pp);
			if ( id < 0 || !EnsureStackSpace(pp) )
			{
				fprintf(stderr, "Line %d Column %d: Production error on LHS '%s'.\n",
				        pp->myToken.line, pp->myToken.column, pp->myToken.szValue);
				return 0;
			}
			pp->stack[++pp->top] = id + 10000;
		}
	}

	if ( !match(T_NONTERMINAL, pp) )
	{
		fprintf(stderr, "Line %d Column %d: Production error. Non-terminal symbol expected.\n",
		        pp->myToken.line,
		        pp->myToken.column);
		return 0;
	}

	if ( !match(T_COLON, pp) )
	{
		fprintf(stderr, "Line %d Column %d: Production error. Expected ':'.\n",
		        pp->myToken.line,
		        pp->myToken.column);
		return 0;
	}

	if ( !rhs(pp) )
		return 0;

	return 1;
}

static int EmitProduction(ParserParams *pp, char **pAction)
{
	char *key = BuildCanonicalProdKey(pp);
	if ( !key )
	{
		fprintf(stderr, "Insufficient memory building production key.\n");
		return 0;
	}

	int f = htFind(pp->pHT, key);
	if ( f == -1 )
	{
		htInsert(pp->pHT, key);
		free(key);

		int x = pp->pTables->countProds;
		if ( x >= pp->pTables->countTempProds )
		{
			int newCap = pp->pTables->countTempProds + 21;
			ArrayProduction *tmp = (ArrayProduction *)realloc(pp->pTables->aProds, sizeof(ArrayProduction) * (size_t)newCap);
			if ( !tmp )
			{
				fprintf(stderr, "Insufficient memory to reallocate productions array!\n");
				return 0;
			}
			pp->pTables->aProds = tmp;
			pp->pTables->countTempProds = newCap;
		}
		pp->pTables->aProds[x].count = pp->top + 1;
		pp->pTables->aProds[x].aSymbols = (Symbol *)malloc(sizeof(Symbol) * (size_t)(pp->top + 1));
		if ( !pp->pTables->aProds[x].aSymbols )
		{
			fprintf(stderr, "Insufficient memory for production array.\n");
			return 0;
		}
		while ( pp->top > 0 )
		{
			int sym = pp->stack[pp->top];
			pp->pTables->aProds[x].aSymbols[pp->top] = (sym >= 10000)
				? pp->pTables->aNonTerminals[sym - 10000]
				: pp->pTables->aTerminals[sym];
			pp->top--;
		}
		pp->pTables->aProds[x].aSymbols[0] = pp->pTables->aNonTerminals[pp->stack[0] - 10000];
		pp->pTables->aProds[x].strAction = *pAction;
		*pAction = NULL;
		pp->pTables->countProds++;
	}
	else
	{
		free(key);
		char *disp = BuildReadableProd(pp);
		fprintf(stderr, "Warning: Duplicate production \"%s\" discarded.\n", disp ? disp : "");
		free(disp);
		pp->numWarnings++;
		pp->top = 0;
	}
	return 1;
}

int rhs(ParserParams *pp)
{
	if ( !symbols_list(pp) )
		return 0;

	while ( pp->myToken.Type == T_VERTBAR || pp->myToken.Type == T_ACTION )
	{
		char *pendingAction = NULL;
		if ( pp->myToken.Type == T_ACTION )
		{
			if ( !pp->pTables->bIgnoreActions && pp->myToken.strAction )
				pendingAction = strdup(pp->myToken.strAction);
			GetNextToken(&(pp->myToken), &(pp->sp));
			if ( pp->myToken.Type != T_VERTBAR && pp->myToken.Type != T_SEMICOLON )
			{
				fprintf(stderr, "Line %d Column %d: Expected '|' or ';' after action.\n",
				        pp->myToken.line, pp->myToken.column);
				free(pendingAction);
				return 0;
			}
		}
		if ( pp->myToken.Type == T_SEMICOLON )
		{
			if ( pendingAction )
			{
				free(pp->myToken.strAction);
				pp->myToken.strAction = pendingAction;
			}
			break;
		}
		if ( !pp->numErrors )
		{
			if ( !EmitProduction(pp, &pendingAction) )
			{
				free(pendingAction);
				return 0;
			}
			free(pendingAction);
		}
		else
		{
			free(pendingAction);
		}

		GetNextToken(&(pp->myToken), &(pp->sp));

		if ( !symbols_list(pp) )
			return 0;
	}

	if ( pp->myToken.Type == T_SEMICOLON )
	{
		if ( !pp->numErrors )
		{
			char *act = NULL;
			if ( !pp->pTables->bIgnoreActions && pp->myToken.strAction )
			{
				act = pp->myToken.strAction;
				pp->myToken.strAction = NULL;
			}
			if ( !EmitProduction(pp, &act) )
			{
				free(act);
				return 0;
			}
			free(act);
			pp->top = -1;
		}
	}

	if ( !match(T_SEMICOLON, pp) )
	{
		fprintf(stderr, "Line %d Column %d: RHS error. Expected ';'.\n",
		        pp->myToken.line,
		        pp->myToken.column);
		return 0;
	}

	return 1;
}

int symbols_list(ParserParams *pp)
{
	int id;

	while ( pp->myToken.Type == T_TERMINAL || pp->myToken.Type == T_NONTERMINAL )
	{
		if ( pp->myToken.Type == T_TERMINAL )
		{
			id = FindOrInsertSymbol(pp->myToken.szValue, T_TERMINAL, pp);
			if ( id < 0 || !EnsureStackSpace(pp) )
			{
				fprintf(stderr, "Line %d Column %d: Failed to record terminal '%s'.\n",
				        pp->myToken.line, pp->myToken.column, pp->myToken.szValue);
				return 0;
			}
			pp->stack[++pp->top] = id;
		}
		else
		{
			id = FindOrInsertSymbol(pp->myToken.szValue, T_NONTERMINAL, pp);
			if ( id < 0 || !EnsureStackSpace(pp) )
			{
				fprintf(stderr, "Line %d Column %d: Failed to record non-terminal '%s'.\n",
				        pp->myToken.line, pp->myToken.column, pp->myToken.szValue);
				return 0;
			}
			pp->stack[++pp->top] = id + 10000;
		}

		GetNextToken(&(pp->myToken), &(pp->sp));
		if ( pp->myToken.Type == T_SCAN_ERROR || pp->myToken.Type == T_UNKNOWN )
			pp->numErrors++;
	}

	return 1;
}
