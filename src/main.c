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

#ifdef HAVE_CONFIG_H
#include "config.h"
#endif
#ifndef PACKAGE_NAME
#define PACKAGE_NAME "vlcGrammarTools"
#endif
#ifndef PACKAGE_VERSION
#define PACKAGE_VERSION "1.0.0"
#endif

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdbool.h>
#include <sys/stat.h>
#include <sys/types.h>
#ifdef _WIN32
  #include <direct.h>
  #define MKDIR(d) _mkdir(d)
#else
  #include <unistd.h>
  #define MKDIR(d) mkdir(d, 0755)
#endif

#include "scanner.h"
#include "parser.h"
#include "symtab.h"
#include "ast.h"
#include "lalr.h"
#include "myoptParser.h"

static void EnsureDirExists(const char *dirPath);
static int FileExists(const char *path);
static int MakeOutputNames(const char *szFileInput, const char *customBase, char *szOutHtml, size_t htmlCap, char *szOutC, size_t cCap);
static void PrintHelpInfo(myopt_Parser_t optParser);
static void PrintLicenseInfo(void);
static void PrintVersionInfo(void);

static void EnsureDirExists(const char *dirPath)
{
    struct stat st = {0};
    if (stat(dirPath, &st) == -1) {
        MKDIR(dirPath);
    }
}

static int FileExists(const char *path)
{
    struct stat st;
    return (stat(path, &st) == 0);
}

static int MakeOutputNames(const char *szFileInput, const char *customBase,
                           char *szOutHtml, size_t htmlCap,
                           char *szOutC, size_t cCap)
{
char prefix[1025];
    int useDefaultDir = 1;
    int pn;

    if (customBase && *customBase != '\0') {
        if (strchr(customBase, '/') != NULL || strchr(customBase, '\\') != NULL)
            useDefaultDir = 0;
        pn = snprintf(prefix, sizeof(prefix), "%s", customBase);
    } else {
        const char *slash1 = strrchr(szFileInput, '/');
        const char *slash2 = strrchr(szFileInput, '\\');
        const char *fname = szFileInput;
        if (slash1 && slash2) fname = (slash1 > slash2 ? slash1 : slash2) + 1;
        else if (slash1) fname = slash1 + 1;
        else if (slash2) fname = slash2 + 1;

        pn = snprintf(prefix, sizeof(prefix), "%s", fname);
        if (pn >= 0 && (size_t)pn < sizeof(prefix)) {
            char *dot = strrchr(prefix, '.');
            if (dot) *dot = '\0';
        }
    }
    if (pn < 0 || (size_t)pn >= sizeof(prefix))
        return 0;

    if (useDefaultDir)
        EnsureDirExists("output");

    const char *dirPrefix = useDefaultDir ? "output/" : "";
    int n1 = snprintf(szOutHtml, htmlCap, "%s%s.html", dirPrefix, prefix);
    int n2 = snprintf(szOutC, cCap, "%s%s.c", dirPrefix, prefix);
    if (n1 < 0 || (size_t)n1 >= htmlCap || n2 < 0 || (size_t)n2 >= cCap)
        return 0;

    int ver = 2;
    while (FileExists(szOutHtml) || FileExists(szOutC)) {
        n1 = snprintf(szOutHtml, htmlCap, "%s%s(%d).html", dirPrefix, prefix, ver);
        n2 = snprintf(szOutC, cCap, "%s%s(%d).c", dirPrefix, prefix, ver);
        if (n1 < 0 || (size_t)n1 >= htmlCap || n2 < 0 || (size_t)n2 >= cCap)
            return 0;
        ver++;
    }
    return 1;
}

static void PrintHelpInfo(myopt_Parser_t optParser)
{
    printf("%s %s – LL(1) / LALR(1) Grammar Parser and Converter\n\n",
           PACKAGE_NAME, PACKAGE_VERSION);
    printf("%s\n", optParser->strUsage);
    printf("Examples:\n");
    printf("  %s grammar_001.grm\n", PACKAGE_NAME);
    printf("  %s -c -o out_converted grammar_022.grm\n\n", PACKAGE_NAME);
}

static void PrintLicenseInfo(void)
{
    printf("Copyright (C) 2013-2026 Vincenzo Lo Cicero.\n");
    printf("\n");
    printf("Author: Vincenzo Lo Cicero.\n");
    printf("Email: vincenzolocicero68@gmail.com\n");
    printf("\n");
    printf("vlcGrammarTools is free software: you can redistribute it and/or modify\n");
    printf("it under the terms of the GNU General Public License as published by\n");
    printf("the Free Software Foundation, either version 3 of the License, or\n");
    printf("(at your option) any later version.\n");
    printf("\n");
    printf("vlcGrammarTools is distributed in the hope that it will be useful,\n");
    printf("but WITHOUT ANY WARRANTY; without even the implied warranty of\n");
    printf("MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the\n");
    printf("GNU General Public License for more details.\n");
    printf("\n");
    printf("You should have received a copy of the GNU General Public License\n");
    printf("along with vlcGrammarTools.  If not, see <http://www.gnu.org/licenses/>.\n");
}

static void PrintVersionInfo(void)
{
    printf("%s %s\n", PACKAGE_NAME, PACKAGE_VERSION);
    printf("Copyright (C) 2013-2026 Vincenzo Lo Cicero.\n");
}

int main(int argc, char **argv)
{
    myopt_Parser_t optParser;
    int32_t idGroupGeneral, idGroupMode;
    int32_t idHelp, idInfo, idVersion, idConvert, idToLL1, idToLALR1, idOutput;
    bool bParseOpt;

    const char *szFileInput = NULL;
    const char *szCustomOut = NULL;
    char szFileOutput_Html[2048];
    char szFileOutput_C[2048];

    optParser = myopt_InitParser();
    if (!optParser) {
        fprintf(stderr, "Error initializing myoptParser.\n");
        return 1;
    }

    idGroupGeneral = myopt_AddGroup(optParser, "General options", false, false);
    myopt_AddOption(optParser, idGroupGeneral, 'h', "help",
                    "Show this help message and exit",
                    false, MOB_OVERRIDE, 0, 0, "");
    myopt_AddOption(optParser, idGroupGeneral, 'i', "info",
                    "Show license information and exit",
                    false, MOB_OVERRIDE, 0, 0, "");
    myopt_AddOption(optParser, idGroupGeneral, 'v', "version",
                    "Show program version and exit",
                    false, MOB_OVERRIDE, 0, 0, "");
    myopt_AddOption(optParser, idGroupGeneral, 'o', "output",
                    "Output file name prefix (without extension)",
                    false, MOB_OVERRIDE, 1, 1, "string");
    myopt_AddOption(optParser, idGroupGeneral, 0, "make_c_parser",
                    "Generate the C parser source file (including semantic actions)",
                    false, MOB_OVERRIDE, 0, 0, "");

    idGroupMode = myopt_AddGroup(optParser, "Grammar conversion", true, false);
    myopt_AddOption(optParser, idGroupMode, 'c', "convert",
                    "Automatically converts LL(1) <-> LALR(1) to the other format",
                    false, MOB_OVERRIDE, 0, 0, "");
    myopt_AddOption(optParser, idGroupMode, 0, "to-ll1",
                    "Force conversion and generation for LL(1) parser",
                    false, MOB_OVERRIDE, 0, 0, "");
    myopt_AddOption(optParser, idGroupMode, 0, "to-lalr1",
                    "Force conversion and generation for LALR(1) parser",
                    false, MOB_OVERRIDE, 0, 0, "");

    myopt_SetPositionalArgsParams(optParser, "GRAMMAR_FILE", 0, 1, "string");

    bParseOpt = myopt_ParseArray(optParser, argc, argv);
    if (optParser->countInternalErrors > 0) {
        fprintf(stderr, "Internal options error: %s\n", optParser->strInternalErrors);
        myopt_FreeParser(optParser);
        return 1;
    }

    idHelp = myopt_LookupLong(optParser, "help");
    if (idHelp >= 0 && optParser->arrayOptArgs[idHelp].countOccurrences > 0) {
        PrintHelpInfo(optParser);
        myopt_FreeParser(optParser);
        return 0;
    }

    idInfo = myopt_LookupLong(optParser, "info");
    if (idInfo >= 0 && optParser->arrayOptArgs[idInfo].countOccurrences > 0) {
        PrintLicenseInfo();
        myopt_FreeParser(optParser);
        return 0;
    }

    idVersion = myopt_LookupLong(optParser, "version");
    if (idVersion >= 0 && optParser->arrayOptArgs[idVersion].countOccurrences > 0) {
        PrintVersionInfo();
        myopt_FreeParser(optParser);
        return 0;
    }

    if (!bParseOpt || optParser->countPosArgs < 1) {
        PrintHelpInfo(optParser);
        if (optParser->strErrors[0] != '\0')
            fprintf(stderr, "%s\n", optParser->strErrors);
        myopt_FreeParser(optParser);
        return 1;
    }

    szFileInput = optParser->arrayPosArgs[0].strValue;

    idOutput = myopt_LookupLong(optParser, "output");
    if (idOutput >= 0 && optParser->arrayOptArgs[idOutput].countOccurrences > 0) {
        szCustomOut = optParser->arrayOptArgs[idOutput].arrayArgs[0].strValue;
    }

    idConvert = myopt_LookupLong(optParser, "convert");
    idToLL1   = myopt_LookupLong(optParser, "to-ll1");
    idToLALR1 = myopt_LookupLong(optParser, "to-lalr1");

    bool optConvert = (idConvert >= 0 && optParser->arrayOptArgs[idConvert].countOccurrences > 0);
    bool optToLL1   = (idToLL1   >= 0 && optParser->arrayOptArgs[idToLL1].countOccurrences > 0);
    bool optToLALR1 = (idToLALR1 >= 0 && optParser->arrayOptArgs[idToLALR1].countOccurrences > 0);
    int32_t idMakeC = myopt_LookupLong(optParser, "make_c_parser");
    bool optMakeCParser = (idMakeC >= 0 && optParser->arrayOptArgs[idMakeC].countOccurrences > 0);


    /* --- 1. GRAMMAR PARSING --- */
    Tables tables;
    InitTables(&tables);
    tables.bIgnoreActions = optMakeCParser ? 0 : 1;
    MakeArrays(&tables);

    int ret = Parse((char *)szFileInput, &tables);
    if (ret) ReallocArrays(&tables);

    if (!ret || tables.countProds == 0) {
        FreeArrays(&tables);
        myopt_FreeParser(optParser);
        return 1;
    }

    /* --- 2. LL(1) AND LALR(1) ANALYSIS --- */
    Ordina(&tables);
    
    if (!CheckGrammarSanity(&tables))
    {
        FreeArrays(&tables);
        myopt_FreeParser(optParser);
        return 1;
    }
    
    MakeNullableSet(&tables);
    MakeFirstSets(&tables);
    MakeFollowSets(&tables);
    MakeTableLL(&tables);

    bool isLL1 = (tables.problemList == NULL);

    LalrTables lalr;
    InitLalrTables(&lalr);
    bool isLALR1 = (BuildLALR1(&tables, &lalr) && lalr.isLALR1);

    if (!isLL1 && !isLALR1) {
        fprintf(stderr, "Error: the grammar in file '%s' is neither LL(1) nor LALR(1).\n", szFileInput);
        FreeLalrTables(&lalr, &tables);
        FreeArrays(&tables);
        myopt_FreeParser(optParser);
        return 1;
    }

    /* Note: LL(1) is a subset of LR(1), not necessarily LALR(1) */
    const char *detectedType = isLL1 ? "LL(1)" : "LALR(1)";
    printf("Grammar detected in file '%s': %s\n", szFileInput, detectedType);

	if (!MakeOutputNames(szFileInput, szCustomOut,
                         szFileOutput_Html, sizeof(szFileOutput_Html),
                         szFileOutput_C, sizeof(szFileOutput_C)))
	{
        fprintf(stderr, "Error: output file path too long.\n");
        FreeLalrTables(&lalr, &tables);
        FreeArrays(&tables);
        myopt_FreeParser(optParser);
        return 1;
    }
    
    /* --- 3. TARGET DECISION & CONVERSION --- */
    bool targetIsLALR1 = !isLL1;
    if (optConvert) {
        targetIsLALR1 = isLL1;
    } else if (optToLALR1) {
        targetIsLALR1 = true;
    } else if (optToLL1) {
        targetIsLALR1 = false;
    }

    ConversionReport report;
    InitConversionReport(&report);
    strcpy(report.sourceType, detectedType);
    strcpy(report.targetType, targetIsLALR1 ? "LALR(1)" : "LL(1)");

    int exitCode = 0;

    if (!targetIsLALR1) {
        if (!isLL1) {
            printf("Conversion from LALR(1) to LL(1) in progress...\n");
            report.converted = 1;
            if (!ConvertLALRtoLL1(&tables, &report)) {
                fprintf(stderr, "Error: The grammar cannot be converted to LL(1) without conflicts.\n");
                if (MakeHtmlFileWithReport(&tables, &report, szFileOutput_Html))
                    printf("Report with conflict analysis saved in '%s'\n", szFileOutput_Html);
                FreeConversionReport(&report);
                FreeLalrTables(&lalr, &tables);
                FreeArrays(&tables);
                myopt_FreeParser(optParser);
                return 1;
            }
            printf("Conversion to LL(1) completed successfully!\n");
        }
        PrintTables(&tables);
        if (!MakeHtmlFileWithReport(&tables, &report, szFileOutput_Html)) {
            exitCode = 1;
        } else if (optMakeCParser) {
            if (report.converted && tables.strEpilogue && strstr(tables.strEpilogue, "ParseLALR1")) {
                fprintf(stderr,
                        "Warning: Generated parser defines ParseLL1(), but the epilogue still references ParseLALR1().\n");
            }
            if (MakeCFile(&tables, szFileOutput_C)) {
                printf("Files '%s' and '%s' generated (LL(1) mode).\n", szFileOutput_Html, szFileOutput_C);
            } else {
                exitCode = 1;
            }
        } else {
            printf("File '%s' generated (LL(1) mode). Use --make_c_parser to generate the C parser.\n", szFileOutput_Html);
        }
    } else {
        if (!isLALR1) {
            fprintf(stderr, "Error: The grammar has LALR(1) conflicts and cannot be represented as LALR(1).\n");
            report.converted = (isLL1 && (optConvert || optToLALR1)) ? 1 : 0;
            report.success = 0;
            AddConversionStep(&report, "LALR(1) conflict detected",
                              "Although this grammar is LL(1), merging LR(0) states introduces LALR(1) lookahead conflicts (LL(1) is a subset of LR(1), not LALR(1)).",
                              &tables);
            if (MakeLalrHtmlFile(&tables, &lalr, &report, szFileOutput_Html))
                printf("Report with conflict analysis saved in '%s'\n", szFileOutput_Html);
            FreeConversionReport(&report);
            FreeLalrTables(&lalr, &tables);
            FreeArrays(&tables);
            myopt_FreeParser(optParser);
            return 1;
        }
        if (isLL1 && (optConvert || optToLALR1)) {
            printf("Conversion from LL(1) to LALR(1) (automaton construction and Action/Goto tables)...\n");
            report.converted = 1;
            report.success = 1;
            AddConversionStep(&report, "Initial LL(1) grammar",
                              "Building LR(0) states and propagating LALR(1) lookaheads for this LL(1) grammar.",
                              &tables);
        }
        if (!MakeLalrHtmlFile(&tables, &lalr, &report, szFileOutput_Html)) {
            exitCode = 1;
        } else if (optMakeCParser) {
            if (report.converted && tables.strEpilogue && strstr(tables.strEpilogue, "ParseLL1")) {
                fprintf(stderr,
                        "Warning: Generated parser defines ParseLALR1(), but the epilogue still references ParseLL1().\n");
            }
            if (MakeLalrCFile(&tables, &lalr, szFileOutput_C)) {
                printf("Files '%s' and '%s' generated (LALR(1) mode).\n", szFileOutput_Html, szFileOutput_C);
            } else {
                exitCode = 1;
            }
        } else {
            printf("File '%s' generated (LALR(1) mode). Use --make_c_parser to generate the C parser.\n", szFileOutput_Html);
        }
    }

    FreeConversionReport(&report);
    FreeLalrTables(&lalr, &tables);
    FreeArrays(&tables);
    myopt_FreeParser(optParser);

    return exitCode;
}
