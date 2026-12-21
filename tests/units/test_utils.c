#include "toy_console_colors.h"

#include "toy_string.h"
#include "toy_function.h"
#include "toy_value.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int test_runFunctionWithVM(void) {
	
	//setup and run the initial bytecode
	Toy_VM vm;
	Toy_initVM(&vm);

	unsigned char* bytecode = Toy_private_makeCodeFromSource("fn answer() { return 42; }", NULL);
	Toy_bindVM(&vm, bytecode, NULL);
	Toy_runVM(&vm);
	Toy_resetVM(&vm, true, true);

	//grab the function by name
	Toy_String* str = Toy_createStringLength(&vm.memoryBucket, "answer", 6);
	Toy_Value* valuePtr = Toy_accessScopeAsPointer(vm.scope, str);

	Toy_Function* fn = TOY_VALUE_AS_FUNCTION(*valuePtr);

	//attempt to run the util
	Toy_Value result = Toy_runFunctionWithVM(&vm, fn);

	if (TOY_VALUE_IS_INTEGER(result) != true ||
		TOY_VALUE_AS_INTEGER(result) != 42
		)
	{
		Toy_String* errstr = Toy_stringifyValue(&vm.memoryBucket, result);
		char* errcstr = Toy_getStringRaw(errstr);
		fprintf(stderr, TOY_CC_ERROR "ERROR: Bad result from the util %s, found '%s'\n" TOY_CC_RESET, "Toy_runFunctionWithVM", errcstr);
		free(errcstr);
		Toy_freeString(errstr);
		Toy_freeValue(result);
		Toy_freeString(str);
		Toy_freeVM(&vm);
		free(bytecode);
		return -1;
	}

	Toy_freeValue(result);
	Toy_freeString(str);
	Toy_freeVM(&vm);
	free(bytecode);

	return 0;
}

int main(void) {
	//run each test set, returning the total errors given
	int total = 0, res = 0;

	//WARN: Testing 'Toy_setInstructionBudget' not yet implemented

	{
		res = test_runFunctionWithVM();
		if (res == 0) {
			printf(TOY_CC_NOTICE "All good\n" TOY_CC_RESET);
		}
		total += res;
	}

	return total;
}
