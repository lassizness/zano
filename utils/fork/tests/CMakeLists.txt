# Native regression tests use the exact same configuration and core libraries
# as the isolated daemon. BUILD_TESTS (upstream historical fixtures) is not used.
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

add_dependencies(native_transaction_terms_test version)
target_link_libraries(native_transaction_terms_test
  currency_core crypto common zlibstatic ethash
  ${CMAKE_THREAD_LIBS_INIT} ${Boost_LIBRARIES} OpenSSL::SSL OpenSSL::Crypto)
if(UNIX AND NOT APPLE)
  target_link_libraries(native_transaction_terms_test rt)
endif()

add_custom_target(native_tests DEPENDS ${native_test_targets})

add_test(NAME native_legacy_boundary
  COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/legacy_boundary_test.py")
add_test(NAME native_genesis_configuration
  COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/configure_devnet_test.py")
