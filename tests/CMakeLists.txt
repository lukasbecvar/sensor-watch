add_executable(sensorwatch_tests
	test_config.cpp
	test_history.cpp
	test_alarm.cpp
	test_sensor.cpp
)

target_link_libraries(sensorwatch_tests PRIVATE
	sensorwatch_core
	sensorwatch_warnings
	GTest::gtest_main
)

target_include_directories(sensorwatch_tests PRIVATE
	${CMAKE_CURRENT_SOURCE_DIR}/../include
)

include(GoogleTest)
gtest_discover_tests(sensorwatch_tests)
