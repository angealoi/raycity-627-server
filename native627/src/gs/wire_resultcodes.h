// rc627gs area "resultcodes": result values the 627 client added (Win32-free, unit tested in
// tests\gs_tests_resultcodes.cpp). Feature 34 (the rows that belong to no other feature area), feature 24.
//
//   PrUseCoupon 8      627 text stCouponExceedNumber (client 0x5AD80C). The 580 mapper 0x59DA80 turns the OUT
//                      result of SetUseCoupon into the client value: 0->0, 1->1, 2->2, 3->3, 4->5, others->1.
//                      Rule (ARBITRARY, feature 24): a procedure result of 8 means "use count exceeded" and is sent
//                      as 8. The procedure side (when it returns 8) is the SQL implementer's.
//   PrUserLogin 14     627 text stLoginFailedGetCharacterList (client 0x70470F). The 580 server ignores the result
//                      of the GetCharacterList execution in the login completion 0x5566A0 and sends a success reply
//                      with an empty list. Rule (arbitrary-rules.csv 09-shutdown "code 14"): when that execution
//                      fails the reply becomes PrUserLogin{0, 14}.
#pragma once
#include <cstdint>

namespace rc627 {
namespace gs {

const int kCouponSpExceeded = 8;
const uint8_t kCouponClientExceeded = 8;
// `legacy` = what the 580 mapper answers for sp_result
inline uint8_t coupon_result(int sp_result, uint8_t legacy) {
    return sp_result == kCouponSpExceeded ? kCouponClientExceeded : legacy;
}

// PrUserLogin object: +20 u8 success, +24 u32 failure code, +60 character list (the argument of 0x567720)
const int kPrUserLoginSuccess = 20, kPrUserLoginCode = 24, kPrUserLoginList = 60;
const uint32_t kLoginCodeCharacterList = 14;
inline void login_reply_character_list_failed(uint8_t* pr_user_login) {
    pr_user_login[kPrUserLoginSuccess] = 0;
    *(uint32_t*)(pr_user_login + kPrUserLoginCode) = kLoginCodeCharacterList;
}

}  // namespace gs
}  // namespace rc627
