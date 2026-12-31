# Native regression tests use the exact same configuration and core libraries
# as the isolated daemon. The former historical harness has been retired.
set(native_test_targets
  modern_protocol_config_test
  genesis_manifest_test
  native_reward_accounting_test
  native_payment_id_test
  native_transaction_terms_test
  pos_wallet_policy_test
  proof_anchor_codec_test
  native_aead_test
  native_rpc_fields_test
  native_rpc_origin_test
  native_fork_choice_test
  native_ring_policy_test
  native_rpc_serializer_test
)

foreach(t IN LISTS native_test_targets)
  add_executable(${t} ${t}.cpp)
  # Release builds also execute assertion-based test checks.
  if(MSVC)
    target_compile_options(${t} PRIVATE /UNDEBUG)
  else()
    target_compile_options(${t} PRIVATE -UNDEBUG)
  endif()
  add_test(NAME native_${t} COMMAND ${t})
endforeach()

target_link_libraries(native_aead_test OpenSSL::Crypto)

foreach(t native_transaction_terms_test native_fork_choice_test native_rpc_serializer_test)
  add_dependencies(${t} version)
  target_link_libraries(${t}
    currency_core crypto common zlibstatic ethash
    ${CMAKE_THREAD_LIBS_INIT} ${Boost_LIBRARIES} OpenSSL::SSL OpenSSL::Crypto)
  if(UNIX AND NOT APPLE)
    target_link_libraries(${t} rt)
  endif()
endforeach()

add_executable(native_hash_vectors_test "${PROJECT_SOURCE_DIR}/tests/hash/main.cpp")
target_link_libraries(native_hash_vectors_test crypto ethash)
list(APPEND native_test_targets native_hash_vectors_test)
foreach(kind fast tree)
  add_test(NAME native_hash_${kind}
    COMMAND native_hash_vectors_test ${kind} "${PROJECT_SOURCE_DIR}/tests/hash/tests-${kind}.txt")
endforeach()

add_custom_target(native_tests DEPENDS ${native_test_targets})

find_program(CP_BASH_EXECUTABLE bash)
if(NOT CP_BASH_EXECUTABLE)
  message(FATAL_ERROR "Native boundary checks require Bash")
endif()
add_test(NAME native_legacy_boundary
  COMMAND "${CP_BASH_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/legacy_boundary_test.sh")
add_test(NAME native_genesis_configuration
  COMMAND "${CMAKE_COMMAND}" "-DTEST_DIR=${CMAKE_CURRENT_BINARY_DIR}/genesis-config-test"
    -P "${CMAKE_CURRENT_SOURCE_DIR}/configure_devnet_test.cmake")
