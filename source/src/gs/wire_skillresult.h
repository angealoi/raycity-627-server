// rc627gs area "skillresult" and rc627ma h_skill_result.cpp (round 21): the result byte of PrImproveSkill in 627
// numbers. Win32-free; tests\gs_tests_skillresult.cpp and tests\ta_tests.cpp include it.
// Spec: specs-20261125\native-round21-skill-result-remap.md (the tables below with their addresses).
//
// The skill replies share one "result -> message" function in the client. 627 put a new value in the middle:
//
//   value  590 client 0xB2FCA3 (pair of the 580 servers)   627 KR client 0xBA034F
//     0    stSkillAcquireGotSkill (wrSuccess)               the same
//     1    stSkillAcquireInsufficientMoney                  the same
//     2    stSkillAcquireInsufficientLevel                  the same
//     3    stSkillAcquireInsufficientSkillLevel             the same
//     4    stSkillAcquireInvalidSkill                       the same
//     5    stFailToAcquireSkill                             the same
//     6    stSucceedToImproveSkill (wrSuccess)              stLearnedSkill                  <- new in 627
//     7    stFailToImproveSkill                             stSucceedToImproveSkill (wrSuccess)
//     8    stNoPower                                        stFailToImproveSkill
//     9    stShowMeTheGP                                    stNoPower
//    10    -                                                stShowMeTheGP
//   title  value > 5: wrImproveSkill, else wrAcquireSkill   value > 6: wrImproveSkill, else wrAcquireSkill
//   PrImproveSkill handler: the new value / level (+14h) is taken and the skill window refreshed when the result is
//                          6 (590 0x563C37 `cmp eax,6`)     7 (627 0x57E0C6 `cmp eax,7`)
//
// Who sends what (580):
//   PrImproveSkill +16h      GameServer 0x6533D0: 4 (not a car skill), 6 (done), 7 (anything else)
//                            MessengerAgent 0x481D20: 4 (no such guild skill), 6 (done; from 0x495A80), 7 (procedure
//                            failed, or 0x495A80 did not find the skill in the guild), 8 (no guild / rank below 0xFE),
//                            9 (guild points short)
//   PrAcquireUserSkill +14h  GameServer 0x6529F0: 0..4           no value above 5: nothing to convert
//   PrAcquireCarSkill +18h   GameServer 0x652C80: 0, 4, 5        the same
//   PrAcquireGuildSkill +14h MessengerAgent 0x482580: 0..4; both clients show 1..4 with a switch of their own
//                            (590 0x564A70, 627 0x57EEFF: the same four texts) and give only 0 to the shared function
// So the only packet whose result has to change is PrImproveSkill, and only the values 6..9.
#pragma once
#include <cstddef>
#include <cstdint>

namespace rc627 {
namespace gs {

// PrImproveSkill object (18h bytes in both servers; the writer sends +14h as u16, then +16h as u8)
const size_t kImproveReplySize = 0x18;
const size_t kImproveReplyValue = 0x14;   // u16: GameServer = improve points left, MessengerAgent = the new level
const size_t kImproveReplyResult = 0x16;  // u8

// what the 580 servers write to +16h
const uint8_t kImprove580Invalid = 4, kImprove580Done = 6, kImprove580Failed = 7, kImprove580NoPower = 8,
              kImprove580NoGuildPoint = 9;
// the same answers in the numbers of the 627 client
const uint8_t kImprove627Invalid = 4, kImprove627Learned = 6, kImprove627Done = 7, kImprove627Failed = 8,
              kImprove627NoPower = 9, kImprove627NoGuildPoint = 10;

// 580 -> 627. Only the four values behind the inserted one move; 0..5 mean the same in both clients, and a value
// the 580 servers never send (10 and above) is left alone.
inline uint8_t improve_result_627(uint8_t result_580) {
    return (result_580 >= kImprove580Done && result_580 <= kImprove580NoGuildPoint) ? (uint8_t)(result_580 + 1)
                                                                                    : result_580;
}

// The writers of both servers read nothing of the object but these two fields (their whole body is in the hook
// tables), so the hooks hand them a copy with the converted result instead of touching the packet that other code
// may still hold. Returns true when the copy differs from the object.
inline bool improve_reply_627(const uint8_t* object, uint8_t* copy) {
    for (size_t i = 0; i < kImproveReplySize; i++) copy[i] = object[i];
    copy[kImproveReplyResult] = improve_result_627(object[kImproveReplyResult]);
    return copy[kImproveReplyResult] != object[kImproveReplyResult];
}

}  // namespace gs
}  // namespace rc627
