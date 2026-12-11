#include "bucket_inspector.h"
#include "ast_inspector.h"
#include "bytecode_inspector.h"
#include "stack_inspector.h"
#include "scope_inspector.h"

#include "toy_console_colors.h"

#include "toy_lexer.h"
#include "toy_parser.h"
#include "toy_compiler.h"
#include "toy_vm.h"

#include "standard_library.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

//error callbacks
static int errorAndExitCallback(const char* msg) {
	fprintf(stderr, TOY_CC_ERROR "Error: %s" TOY_CC_RESET "\n", msg);
	exit(-1);
}

static int errorAndContinueCallback(const char* msg) {
	return fprintf(stderr, TOY_CC_ERROR "Error: %s" TOY_CC_RESET "\n", msg);
}

static int assertFailureAndExitCallback(const char* msg) {
	fprintf(stderr, TOY_CC_ASSERT "Assert Failure: %s" TOY_CC_RESET "\n", msg);
	exit(-1);
}

static int assertFailureAndContinueCallback(const char* msg) {
	return fprintf(stderr, TOY_CC_ASSERT "Assert Failure: %s" TOY_CC_RESET "\n", msg);
}

static int noOpCallback(const char* msg) {
	//NO-OP
	(void)msg;
	return 0;
}

static int silentExitCallback(const char* msg) {
	//NO-OP
	(void)msg;
	exit(-1);
}

//handle command line arguments
typedef struct Settings {
	bool error;
	bool help;
	bool version;
	const char* script;
	bool silentPrint;
	bool silentAssert;
	unsigned int instructionBudget;
	unsigned char verbosity; //0 = None, 1 = simple, 2 = extra, 3 = all, 255 = suppress everything
} Settings;

void usageInfo(int argc, const char* argv[]) {
	(void)argc;
	printf("Usage: %s [ -h | -v | -f script.toy ] [-d]\n\n", argv[0]);
}

void helpInfo(int argc, const char* argv[]) {
	usageInfo(argc, argv);

	printf("The Toy Scripting Language, leave arguments blank for an interactive REPL.\n\n");

	printf("  -h,\t--help\t\t\tShow this help then exit.\n");
	printf("  -v,\t--version\t\tShow version and copyright information then exit.\n");
	printf("  -f,\t--file script\t\tParse, compile and execute the file then exit.\n");
	printf("  \t--silent-print\t\tSuppress output from the print keyword.\n");
	printf("  \t--silent-assert\t\tSuppress output from the assert keyword.\n");
	printf("  \t--instruction-budget=N\tSet the internal instruction budget, to avoid hanging loops.\n");
	printf("  -d,\t--verbose\t\tPrint debugging information about the given code.\n");
	printf("  -dd,\t--verbose-extra\t\tSame as above, but also prints information about the VM's internal state.\n");
	printf("  -ddd,\t--verbose-all\t\tSame as above, but print all internal information, including incomplete or inaccurate tool data.\n");
	printf("  -q,\t--quiet\t\t\tSuppress all output from the repl (does not affect the language's outputs and errors).\n");
}

void versionInfo(int argc, const char* argv[]) {
	(void)argc;
	(void)argv;
	printf("The Toy Scripting Language, Version %d.%d.%d %s\n\n", TOY_VERSION_MAJOR, TOY_VERSION_MINOR, TOY_VERSION_PATCH, TOY_VERSION_BUILD);

	//copy/pasted from the license file - there's a way to include it directly, but it's too finnicky to bother
	const char* license = 
		"Copyright (c) 2020-2026 Kayne Ruse, KR Game Studios\n"
		"\n"
		"This software is provided 'as-is', without any express or implied\n"
		"warranty. In no event will the authors be held liable for any damages\n"
		"arising from the use of this software.\n"
		"\n"
		"Permission is granted to anyone to use this software for any purpose,\n"
		"including commercial applications, and to alter it and redistribute it\n"
		"freely, subject to the following restrictions:\n"
		"\n"
		"1. The origin of this software must not be misrepresented; you must not\n"
		"claim that you wrote the original software. If you use this software\n"
		"in a product, an acknowledgment in the product documentation would be\n"
		"appreciated but is not required.\n"
		"2. Altered source versions must be plainly marked as such, and must not be\n"
		"misrepresented as being the original software.\n"
		"3. This notice may not be removed or altered from any source distribution.\n"
		"\n"
	;

	printf("%s",license);
}

//util macro
#define CSTR_MATCH(FIRST, SECOND) (strlen(FIRST) == strlen(SECOND) && strcmp(FIRST, SECOND) == 0)

Settings parseSettings(int argc, const char* argv[]) {
	Settings settings = {0};

	for (int i = 1; i < argc; i++) {
		if (CSTR_MATCH(argv[i], "-h") || CSTR_MATCH(argv[i], "--help")) {
			settings.help = true;
		}

		else if (CSTR_MATCH(argv[i], "-v") || CSTR_MATCH(argv[i], "--version")) {
			settings.version = true;
		}

		else if (CSTR_MATCH(argv[i], "-f") || CSTR_MATCH(argv[i], "--file")) {
			if (argc <= i + 1) {
				settings.error = true;
				break;
			}

			if (settings.script != NULL) {
				fprintf(stderr, TOY_CC_ERROR "ERROR: No more than one entry script file allowed\n" TOY_CC_RESET);
				settings.error = true;
				break;
			}

			i++;
			settings.script = argv[i];
		}

		else if (CSTR_MATCH(argv[i], "--silent-print")) {
			settings.silentPrint = true;
		}

		else if (CSTR_MATCH(argv[i], "--silent-assert")) {
			settings.silentAssert = true;
		}

		else if (strncmp(argv[i], "--instruction-budget=", 21) == 0) {
			unsigned int budget = 0;
			if (sscanf(argv[i], "--instruction-budget=%u", &budget) == 1) {
				settings.instructionBudget = budget;
			}
		}

		else if (CSTR_MATCH(argv[i], "-d") || CSTR_MATCH(argv[i], "--verbose")) {
			settings.verbosity = 1;
		}

		else if (CSTR_MATCH(argv[i], "-dd") || CSTR_MATCH(argv[i], "--verbose-extra")) {
			settings.verbosity = 2;
		}

		else if (CSTR_MATCH(argv[i], "-ddd") || CSTR_MATCH(argv[i], "--verbose-all")) {
			settings.verbosity = 3;
		}

		else if (CSTR_MATCH(argv[i], "-q") || CSTR_MATCH(argv[i], "--quiet")) {
			settings.verbosity = 255;
		}

		else {
			settings.error = true;
		}
	}

	return settings;
}

//repl function
int repl(const char* filepath, unsigned char verbosity) {
	//output options
	Toy_setPrintCallback(puts);
	Toy_setErrorCallback(errorAndContinueCallback);
	Toy_setAssertFailureCallback(assertFailureAndContinueCallback);

	//stuff for user input
	char prompt[256];
	Toy_private_getFileName(prompt, filepath, 256);
	unsigned int INPUT_BUFFER_SIZE = 4096;
	char inputBuffer[INPUT_BUFFER_SIZE];
	memset(inputBuffer, 0, INPUT_BUFFER_SIZE);

	Toy_VM vm;
	Toy_initVM(&vm);

	if (verbosity != 255) {
		printf("%s> ", prompt); //shows the terminal prompt and begin
	}

	//read from the terminal
	while(fgets(inputBuffer, INPUT_BUFFER_SIZE, stdin)) {
		//work around fgets() adding a newline
		unsigned int length = strlen(inputBuffer);
		if (inputBuffer[length - 1] == '\n') {
			inputBuffer[--length] = '\0';
		}

		//check for empty input (or only whitespace)
		if (length == 0 || inputBuffer[ strspn(inputBuffer, " \r\n\t") ] == '\0') {
			if (verbosity != 255) {
				printf("%s> ", prompt); //shows the terminal prompt and restart
			}
			continue;
		}

		//exit the repl
		if (CSTR_MATCH(inputBuffer, "exit") || CSTR_MATCH(inputBuffer, "quit")) {
			break;
		}

		//parse the input, prep the VM for execution
		Toy_Bucket* bucket = Toy_allocateBucket(TOY_BUCKET_IDEAL);
		Toy_Lexer lexer;
		Toy_bindLexer(&lexer, inputBuffer);
		Toy_Parser parser;
		Toy_bindParser(&parser, &lexer);
		Toy_Ast* ast = Toy_scanParser(&bucket, &parser);

		//parsing error, retry
		if (parser.error || ast == NULL) {
			if (verbosity != 255) {
				printf("%s> ", prompt); //shows the terminal prompt
			}
			continue;
		}

		if (verbosity >= 3 && verbosity < 100) { //only shows for 3 because its incomplete
			inspect_ast(ast);
		}

		unsigned char* bytecode = Toy_compileToBytecode(ast);
		Toy_freeBucket(&bucket); //no need to for the GC here

		if (bytecode == NULL) {
			if (verbosity != 255) {
				printf("%s> ", prompt);
			}
			continue;
		}

		//show the bytecode layout
		if (verbosity >= 1 && verbosity < 100) {
			inspect_bytecode(bytecode);
		}

		if (vm.scope == NULL) {
			Toy_bindVM(&vm, bytecode, NULL);
			initStandardLibrary(&vm);
		}
		else {
			Toy_bindVM(&vm, bytecode, NULL);
			vm.scope = Toy_popScope(vm.scope); //BUGFIX: hacky fix, wastes too much memory but at least the repl works
		} //TODO: the repl needs tests too

		//run
		Toy_runVM(&vm);

		int depthBeforeGC = 0;
		int depthAfterGC = 0;

		//show the runtime state of the VM
		if (verbosity >= 1 && verbosity < 100) {
			inspect_stack(vm.stack);
			inspect_scope(vm.scope, 0);

			depthBeforeGC = inspect_bucket(&vm.memoryBucket);
		}

		//show the memory info, which is hard to parse manually
		if (verbosity >= 2 && verbosity < 100) {
			depthBeforeGC = inspect_bucket(&vm.memoryBucket);
		}

		//free the memory, and leave the VM ready for the next loop
		Toy_resetVM(&vm, true, true);

		if (verbosity >= 2 && verbosity < 100) {
			depthAfterGC = inspect_bucket(&vm.memoryBucket);

			printf("GC Report: %d -> %d\n", depthBeforeGC, depthAfterGC);
		}

		//BUG: Toy references the bytecode to avoid excess copying, but this means freeing the bytecode each loop will break the repl
		//Therefore, the bytecode must persist for the duration of the program's runtime

		//free(bytecode);

		if (verbosity != 255) {
			printf("%s> ", prompt); //shows the terminal prompt
		}
	}

	//cleanup all memory
	Toy_freeVM(&vm);

	return 0;
}

//main file
int main(int argc, const char* argv[]) {
	//if there's args, process them
	Settings settings = parseSettings(argc, argv);
	if (settings.error) {
		usageInfo(argc, argv);
		return 1;
	}

	//configure the output options
	Toy_setPrintCallback(settings.silentPrint ? noOpCallback : puts);
	Toy_setErrorCallback(errorAndExitCallback);
	Toy_setAssertFailureCallback(settings.silentAssert ? silentExitCallback : assertFailureAndExitCallback);

	//process
	if (settings.help) {
		helpInfo(argc, argv);
	}
	else if (settings.version) {
		versionInfo(argc, argv);
	}
	else if (settings.script != NULL) {
		//read the source file
		int size;
		unsigned char* source = Toy_private_readFile(settings.script, &size);

		//check the file
		if (source == NULL) {
			if (size == 0) {
				fprintf(stderr, TOY_CC_ERROR "ERROR: Could not parse an empty file '%s', exiting\n" TOY_CC_RESET, settings.script);
				return -1;
			}

			else if (size == -1) {
				fprintf(stderr, TOY_CC_ERROR "ERROR: File not found '%s', exiting\n" TOY_CC_RESET, settings.script);
				return -1;
			}

			else {
				fprintf(stderr, TOY_CC_ERROR "ERROR: Unknown error while reading file '%s', exiting\n" TOY_CC_RESET, settings.script);
				return -1;
			}
		}

		char workingDir[256];
		Toy_private_getWorkingDir(workingDir, settings.script, 256);

		//compile the source code
		Toy_Lexer lexer;
		Toy_bindLexer(&lexer, (char*)source);

		Toy_Parser parser;
		Toy_bindParser(&parser, &lexer);
		Toy_adjustParserWorkingDirectory(&parser, workingDir);

		Toy_Bucket* bucket = Toy_allocateBucket(TOY_BUCKET_IDEAL);
		Toy_Ast* ast = Toy_scanParser(&bucket, &parser);

		if (ast == NULL) {
			Toy_freeBucket(&bucket);
			free(source);
			return -1;
		}

		//incomplete AST info
		if (settings.verbosity >= 3 && settings.verbosity < 100) {
			inspect_ast(ast);
		}

		unsigned char* bytecode = Toy_compileToBytecode(ast);
		Toy_freeBucket(&bucket);
		free(source);

		if (bytecode == NULL) {
			return -1;
		}

		if (settings.verbosity >= 1 && settings.verbosity < 100) {
			inspect_bytecode(bytecode);
		}

		//run the compiled code
		Toy_VM vm;
		Toy_initVM(&vm);
		Toy_bindVM(&vm, bytecode, NULL);
		initStandardLibrary(&vm);

		Toy_setInstructionBudget(&vm, settings.instructionBudget);

		if (settings.verbosity >= 2 && settings.verbosity < 100) {
			printf(TOY_CC_NOTICE "Instruction budget set to %u\n" TOY_CC_RESET, settings.instructionBudget);
		}

		Toy_runVM(&vm);

		if (settings.verbosity >= 2 && settings.verbosity < 100) {
			printf(TOY_CC_NOTICE "Final instruction budget state: %u / %u\n" TOY_CC_RESET, vm.instructionCounter, vm.instructionBudget);
		}

		//print the debug info
		if (settings.verbosity >= 1 && settings.verbosity < 100) {
			inspect_stack(vm.stack);
			inspect_scope(vm.scope, 0);
		}

		//extra bucket info
		if (settings.verbosity >= 2 && settings.verbosity < 100) {
			inspect_bucket(&vm.memoryBucket);
		}

		//cleanup
		Toy_freeVM(&vm);
		free(bytecode);
	}
	else {
		repl(argv[0], settings.verbosity);
	}

	return 0;
}
