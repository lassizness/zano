#include "gtest/gtest.h"
#include "currency_core/currency_format_utils_abstract.h"
#include "currency_core/currency_format_utils_transactions.h"

TEST(prepare_outputs_for_key_offsets, size_lower_than_2)
{
  for (size_t size{}; size < 2; ++size)
  {
    std::vector<currency::tx_source_entry::output_entry> outputs(size);
    size_t index{SIZE_MAX};

    ASSERT_EQ(currency::prepare_outputs_entries_for_key_offsets(outputs, 0, index), outputs);
    ASSERT_EQ(index, 0);
  }
}

TEST(prepare_outputs_for_key_offsets, pass_index_greater_or_equal_to_length_of_outputs_container)
{
  const std::vector<currency::tx_source_entry::output_entry> outputs(2);

  {
    auto index{crypto::rand<size_t>()};
    const auto index_before_preparing_outputs{index};

    ASSERT_TRUE(currency::prepare_outputs_entries_for_key_offsets(outputs, outputs.size(), index).empty());
    ASSERT_EQ(index, index_before_preparing_outputs);
  }

  {
    auto index{crypto::rand<size_t>()};
    const auto index_before_preparing_outputs{index};

    ASSERT_TRUE(currency::prepare_outputs_entries_for_key_offsets(outputs, outputs.size() + 1, index).empty());
    ASSERT_EQ(index, index_before_preparing_outputs);
  }

  {
    auto index{crypto::rand<size_t>()};
    const auto index_before_preparing_outputs{index};

    ASSERT_TRUE(currency::prepare_outputs_entries_for_key_offsets(outputs, SIZE_MAX - 1, index).empty());
    ASSERT_EQ(index, index_before_preparing_outputs);
  }

  {
    auto index{crypto::rand<size_t>()};
    const auto index_before_preparing_outputs{index};

    ASSERT_EQ(currency::prepare_outputs_entries_for_key_offsets(outputs, SIZE_MAX, index), outputs);
    ASSERT_EQ(index, index_before_preparing_outputs);
  }
}

TEST(prepare_outputs_for_key_offsets, numeric_references_sort_and_keep_real_output)
{
  using currency::tx_source_entry;
  const std::vector<tx_source_entry::output_entry> outputs{
    {uint64_t(31), currency::null_pkey}, {uint64_t(4), currency::null_pkey},
    {uint64_t(12), currency::null_pkey}};
  const std::vector<tx_source_entry::output_entry> expected{
    {uint64_t(4), currency::null_pkey}, {uint64_t(8), currency::null_pkey},
    {uint64_t(19), currency::null_pkey}};
  size_t real_index = SIZE_MAX;
  ASSERT_EQ(currency::prepare_outputs_entries_for_key_offsets(outputs, 0, real_index), expected);
  ASSERT_EQ(real_index, 2);
  ASSERT_EQ(currency::prepare_outputs_entries_for_key_offsets(outputs, 1, real_index), expected);
  ASSERT_EQ(real_index, 0);
}

TEST(prepare_outputs_for_key_offsets, index_will_not_be_changed_if_old_index_is_size_max)
{
  using currency::tx_source_entry;
  const std::vector<tx_source_entry::output_entry> outputs{
    {uint64_t(11), currency::null_pkey}, {uint64_t(3), currency::null_pkey}};
  const std::vector<tx_source_entry::output_entry> expected{
    {uint64_t(3), currency::null_pkey}, {uint64_t(8), currency::null_pkey}};
  size_t real_index = 42;
  ASSERT_EQ(currency::prepare_outputs_entries_for_key_offsets(outputs, SIZE_MAX, real_index), expected);
  ASSERT_EQ(real_index, 42);
}
