##########################################################################################
### Change the next line for making new tests
##########################################################################################
set (TESTPROJECT SignalLoadTest)

include (../CMakeTestCommon.txt)
target_include_directories(${TESTNAME} BEFORE PRIVATE
	${CMAKE_CURRENT_SOURCE_DIR}/../../Framework/PluginCpp
	${CMAKE_CURRENT_SOURCE_DIR}/../../Framework/HeadersDev/CppDynamic
)

##########################################################################################
### Add Custom CMake Code after here
##########################################################################################
