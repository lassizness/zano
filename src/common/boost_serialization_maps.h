// Copyright (c) 2014-2026 Zano Project
// Distributed under the MIT/X11 software license, see the accompanying
// file COPYING or http://www.opensource.org/licenses/mit-license.php.

#pragma once
#include <type_traits>
#ifndef DISABLE_PFR_SERIALIZATION_SELFCHECK
  #include <boost/pfr.hpp>
#endif
#define BEGIN_BOOST_SERIALIZATION()     template <class t_archive> void serialize(t_archive &_arch, const unsigned int ver) {

template<size_t A, size_t B> struct TAssertEquality {
  static_assert(A == B, "Serialization map is not updated, sizeof() missmatch");
  static constexpr bool _cResult = (A == B);
};

//experemental feature: self-validated serialization map, needed to not forget add new members to serialization maps
#define BEGIN_BOOST_SERIALIZATION_SV(sz)  BEGIN_BOOST_SERIALIZATION()  \
              static constexpr bool _cIsEqual = TAssertEquality<sz, sizeof(*this)>::_cResult;



#define BOOST_SERIALIZE(x)    _arch & x;
#define BOOST_SERIALIZE_BASE_CLASS(class_type)    _arch & static_cast<class_type&>(*this);


#define END_BOOST_SERIALIZATION()       }

#define BOOST_SERIALIZATION_DO_ON_LOADING(custom_code)  \
  if (typename t_archive::is_loading())                 \
  {                                                     \
    custom_code;                                        \
  }

#define BOOST_SERIALIZATION_DO_ON_SAVING(custom_code)   \
  if (typename t_archive::is_saving())                  \
  {                                                     \
    custom_code;                                        \
  }



/**********************************************************************************************************************************
  This serialization closing macro adds self-validation by checking the total number of fields in the structure using boost::pfr.

  Note: "num_fields" does NOT represent the number of fields included in the serialization. Instead, it indicates the total number
  of fields in the structure, some of which might not be included in the serialization for valid reasons. If someone adds new 
  fields to the structure but forgets to update the serialization map, the compilation will fail. Any update to "num_fields" must
  be accompanied by a thorough review of the serialization map to ensure no fields are omitted.
**********************************************************************************************************************************/

template <std::size_t Expected, std::size_t Actual>
struct if_you_see_this_check_END_BOOST_SERIALIZATION_TOTAL_FIELDS_macro;

template <class T, std::size_t Expected>
using validate_fields_t = std::conditional_t<(boost::pfr::tuple_size_v<T> == Expected), int, if_you_see_this_check_END_BOOST_SERIALIZATION_TOTAL_FIELDS_macro<Expected, boost::pfr::tuple_size_v<T>>>;

template<std::size_t expected, std::size_t actual>
constexpr bool static_check_num_eq() { static_assert(expected == actual, "numbers mismatched -- see static_check_num_eq<expected, actual> in the instantiation below"); return expected == actual; }


#ifndef DISABLE_PFR_SERIALIZATION_SELFCHECK
  #define END_BOOST_SERIALIZATION_TOTAL_FIELDS(num_fields) { using _check = validate_fields_t<std::remove_reference<decltype(*this)>::type, num_fields>; static_assert(sizeof(_check) != 999, "Dummy Assert"); } }
  #define STATIC_CHECK_TYPE_TOTAL_FIELDS(T, num_fields, msg) static_assert(static_check_num_eq<boost::pfr::tuple_size_v<T>, (num_fields)>(), "====> ERROR: number of fields for type " #T " has changed; " msg)
#else
  #define END_BOOST_SERIALIZATION_TOTAL_FIELDS(num_fields) END_BOOST_SERIALIZATION()
  #define STATIC_CHECK_TYPE_TOTAL_FIELDS(T, num_fields, msg)
#endif

#define BOOST_SERIALIZATION_CURRENT_ARCHIVE_VER(current_version) static const unsigned int current_boost_version_serialization_version = current_version;

#define LOOP_BACK_BOOST_SERIALIZATION_VERSION(type) BOOST_CLASS_VERSION(type, type::current_boost_version_serialization_version);
