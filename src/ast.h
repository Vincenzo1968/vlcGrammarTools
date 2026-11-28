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

#ifndef AST_H
#define AST_H

#include <stdio.h>
#include "symtab.h"
#include "scanner.h"

#define T_EMPTY -1
#define T_DOLLAR -2

#define ARRAY_SIZE(Array) \
   (sizeof(Array) / sizeof((Array)[0]))

typedef struct tagTerminalList
{
	int idSymbol;
	struct tagTerminalList *next;
} TerminalList;

typedef struct tagProdsList
{
	int idProd;
	struct tagProdsList *next;
} ProdsList;

typedef struct tagProblemList
{
	int idNonTerminal;
	int idTerminal;
	struct tagProblemList *next;
} ProblemList;

typedef struct tagSymbol
{
	TokenTypeEnum Type;
	int id;
	char *strLexeme;
	int bNullable;
	TerminalList *pFirstSet;
	TerminalList *pFollowSet;
} Symbol;

typedef struct tagArrayProduction
{
	int count;
	Symbol *aSymbols;
	char *strAction;
} ArrayProduction;

typedef struct tagTables
{
	int countTempNonTerminals;
	int countNonTerminals;
	Symbol *aNonTerminals;

	int countTempTerminals;
	int countTerminals;
	Symbol *aTerminals;

	int countTempProds;
	int countProds;
	ArrayProduction *aProds;

	ProdsList ***tableLL;

	ProblemList *problemList;

	int startSymbolId;
	char *strPrologue;
	char *strEpilogue;
	int bIgnoreActions;
} Tables, *pTables;

void FreeProblemList(ProblemList *first);
ProblemList* NewNodeProblemList(ProblemList *Elem);
ProblemList* AppendProblemList(ProblemList *Elem, ProblemList *first);

void FreeTerminalList(TerminalList *first);
TerminalList* NewNodeTerminalList(TerminalList *Elem);
TerminalList* AppendTerminalList(TerminalList *Elem, TerminalList *first, int bNonEmpty);

void FreeProdsList(ProdsList *first);
ProdsList* NewNodeProdsList(ProdsList *Elem);
ProdsList* AppendProdsList(ProdsList *Elem, ProdsList *first);

void InitTables(Tables *pTables);
void PrintTables(Tables *pTables);
void ReallocArrays(Tables *pTables);
void MakeArrays(Tables *pTables);
void FreeArrays(Tables *pTables);

void Ordina(Tables *pTables);

int CheckGrammarSanity(const Tables *pTables);

void MakeNullableSet(Tables *pTables);
void MakeFirstSets(Tables *pTables);
void MakeFollowSets(Tables *pTables);

void MakeTableLL(Tables *pTables);

int MakeHtmlFile(Tables *pTables, const char *szFileName);

char* TranslateSemanticAction(const char *rawCode, int rhsLen, const char *lhsExpr, const char *rhsFmt);
int MakeCFile(Tables *pTables, const char *szFileName);

void PrintHtmlEscaped(FILE *fp, const char *s);
int IsValidCIdent(const char *s);
void PrintCSanitizedComment(FILE *fp, const char *s);

#endif /* AST_H */
