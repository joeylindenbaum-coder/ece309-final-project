# CMake generated Testfile for 
# Source directory: /Users/joeylindenbaum/Downloads/Final_starter
# Build directory: /Users/joeylindenbaum/Downloads/Final_starter/build
# 
# This file includes the relevant testing commands required for 
# testing this directory and lists subdirectories to be tested as well.
add_test(p2_regression "/Users/joeylindenbaum/Downloads/Final_starter/build/test_p2")
set_tests_properties(p2_regression PROPERTIES  WORKING_DIRECTORY "/Users/joeylindenbaum/Downloads/Final_starter/build" _BACKTRACE_TRIPLES "/Users/joeylindenbaum/Downloads/Final_starter/CMakeLists.txt;117;add_test;/Users/joeylindenbaum/Downloads/Final_starter/CMakeLists.txt;0;")
add_test(p3_tool_loop "/Users/joeylindenbaum/Downloads/Final_starter/build/test_loop")
set_tests_properties(p3_tool_loop PROPERTIES  WORKING_DIRECTORY "/Users/joeylindenbaum/Downloads/Final_starter/build" _BACKTRACE_TRIPLES "/Users/joeylindenbaum/Downloads/Final_starter/CMakeLists.txt;121;add_test;/Users/joeylindenbaum/Downloads/Final_starter/CMakeLists.txt;0;")
add_test(final "/Users/joeylindenbaum/Downloads/Final_starter/build/test_final")
set_tests_properties(final PROPERTIES  WORKING_DIRECTORY "/Users/joeylindenbaum/Downloads/Final_starter/build" _BACKTRACE_TRIPLES "/Users/joeylindenbaum/Downloads/Final_starter/CMakeLists.txt;125;add_test;/Users/joeylindenbaum/Downloads/Final_starter/CMakeLists.txt;0;")
add_test(e2e "bash" "/Users/joeylindenbaum/Downloads/Final_starter/tests/e2e/run_e2e.sh" "/Users/joeylindenbaum/Downloads/Final_starter/build/miniharness")
set_tests_properties(e2e PROPERTIES  WORKING_DIRECTORY "/Users/joeylindenbaum/Downloads/Final_starter" _BACKTRACE_TRIPLES "/Users/joeylindenbaum/Downloads/Final_starter/CMakeLists.txt;144;add_test;/Users/joeylindenbaum/Downloads/Final_starter/CMakeLists.txt;0;")
