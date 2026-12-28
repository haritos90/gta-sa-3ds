// Partial: declarations are added as decompiled units need them.
#pragma once

#include "../Core/dma.h"

// the script conversations' node pool, the nodes of the one being set up, and
// the conversations. Real names unknown: Android has the literals
#define NUM_CONVERSATION_NODES 50      // real name unknown
#define NUM_TEMP_CONVERSATION_NODES 12 // real name unknown
#define NUM_CONVERSATIONS 14           // real name unknown
#define CONVERSATION_NODE_NAME_LEN                                             \
  6 // real name unknown: the characters copied of a node's name and links
#define CONVERSATION_NODE_NAME_SIZE                                            \
  8 // real name unknown: a node's name and links, text keys

// CConversationForPed's timings (ms) and where the player must be for a
// conversation
#define CONVERSATION_RESTART_TIME                                              \
  10000 // real name unknown: away this long, the ped says his line again
#define CONVERSATION_LINE_TIME                                                 \
  4000 // real name unknown: a line lasts this long before the next
#define CONVERSATION_SUBTITLE_TIME 4000 // real name unknown
#define CONVERSATION_ANSWER_DELAY                                              \
  400 // real name unknown: the player can answer this long after a line starts
#define CONVERSATION_RANGE 4.0f // real name unknown
#define CONVERSATION_MAX_PLAYER_SPEED                                          \
  0.01f // real name unknown: the player's 2D move speed
#define CONVERSATION_DAMAGED_TIME                                              \
  6000 // real name unknown: none this long after the player hurt the ped

// CPedToPlayerConversations::m_Topic's values, in the order of the
// CONV_LIKE/CONV_DISL speech contexts. Update picks them with
// CGeneral::GetRandomNumberInRange, whose top is left out: gang peds talk of
// the last two, others of the ones before the weather
#define P2P_TOPIC_CAR 0            // real name unknown
#define P2P_TOPIC_CLOTHES 1        // real name unknown
#define P2P_TOPIC_HAIR 2           // real name unknown
#define P2P_TOPIC_PHYSIQUE 3       // real name unknown
#define P2P_TOPIC_SHOES 4          // real name unknown
#define P2P_TOPIC_SMELL 5          // real name unknown
#define P2P_TOPIC_TATTOO 6         // real name unknown
#define P2P_TOPIC_WEATHER 7        // real name unknown
#define P2P_TOPIC_WHERE_YOU_FROM 8 // real name unknown
#define P2P_TOPIC_GANGBANG 9       // real name unknown
#define NUM_P2P_TOPICS 10          // real name unknown

// CPedToPlayerConversations::Update's tuning: when a random ped opens, his
// likes and dislikes (a stat plus his own taste, RandomSeed's low bits less
// half their range), and the timings (ms) of the replies
#define P2P_CONVERSATION_INTERVAL                                              \
  30000 // real name unknown: from the last conversation with the player
#define P2P_PEDS_TRIED_PER_FRAME 8  // real name unknown
#define P2P_CONVERSATION_RANGE 7.0f // real name unknown
#define P2P_CAR_RANGE                                                          \
  20.0f // real name unknown: the player's last car is this near the ped
#define P2P_LIKE_CAR_HEALTH 800.0f // real name unknown
#define P2P_RESPECT_RANDOM_MASK                                                \
  511 // real name unknown: the clothes', hair's and smell's taste
#define P2P_RESPECT_RANDOM_OFFSET 256.0f // real name unknown
#define P2P_LIKE_CLOTHES_RESPECT 500     // real name unknown: the hair's too
#define P2P_DISLIKE_CLOTHES_RESPECT 150  // real name unknown: the hair's too
#define P2P_DISLIKE_HAIR_BUDGET 5.0f // real name unknown: the haircut cost less
#define P2P_PHYSIQUE_RANDOM_MASK 255 // real name unknown
#define P2P_PHYSIQUE_RANDOM_OFFSET 128.0f // real name unknown
#define P2P_LIKE_PHYSIQUE_MUSCLE 400      // real name unknown
#define P2P_LIKE_PHYSIQUE_FAT 250         // real name unknown: at most
#define P2P_DISLIKE_PHYSIQUE_MUSCLE                                            \
  200 // real name unknown: muscle over fat, at most
#define P2P_DISLIKE_PHYSIQUE_FAT 500   // real name unknown
#define P2P_SHOES_RANDOM_MASK 1023     // real name unknown
#define P2P_SHOES_RANDOM_OFFSET 512.0f // real name unknown
#define P2P_LIKE_SHOES_RESPECT 700     // real name unknown
#define P2P_DISLIKE_SHOES_RESPECT 300  // real name unknown
#define P2P_LIKE_SMELL_APPEAL 700      // real name unknown
#define P2P_DISLIKE_SMELL_APPEAL 300   // real name unknown
#define P2P_TATTOO_RANDOM_RANGE 1000   // real name unknown
#define P2P_LIKE_TATTOO 700            // real name unknown
#define P2P_DISLIKE_TATTOO 300         // real name unknown
#define P2P_LIKE_WEATHER_WIND 0.1f     // real name unknown: calmer than this
#define P2P_DISLIKE_WEATHER_WIND 0.5f  // real name unknown
#define P2P_LIKE_WEATHER_HOURS_START                                           \
  6 // real name unknown: the calm is liked after this hour
#define P2P_LIKE_WEATHER_HOURS_END 20 // real name unknown: and before this one
#define P2P_EYEING_PLAYER_CHANCE_MASK                                          \
  4095                          // real name unknown: a 1 in 4096 chance
#define P2P_LOOK_AT_TIME 100000 // real name unknown
#define P2P_LOOK_AT_PRIORITY                                                   \
  8 // real name unknown: the ped's and the player's look at each other (the
    // default is 3)
#define P2P_REPLY_TIME                                                         \
  4000 // real name unknown: the player has this long to answer
#define P2P_ATTACK_CHANCE                                                      \
  75 // real name unknown: percent, a gang ped attacks on the player's yes
#define P2P_INSULTED_ATTACK_CHANCE                                             \
  40 // real name unknown: percent, after the player's no to a dislike
#define P2P_ATTACK_DELAY                                                       \
  2000 // real name unknown: the ped stands this long first
#define P2P_FINAL_WORD_DELAY 3000 // real name unknown
#define P2P_FINISH_TIME 2500      // real name unknown

class CConversationForPed;
class CConversationNode;
class CPed;
class CTempConversationNode;

class CConversationNode {
public:
  char m_Name[CONVERSATION_NODE_NAME_SIZE];
  Int16 m_NodeYes;
  Int16 m_NodeNo;
  Int32 m_Speech;
  Int32 m_SpeechY;
  Int32 m_SpeechN;
  void Clear();
  void ClearRecursively();
};

class CTempConversationNode {
public:
  char m_Name[CONVERSATION_NODE_NAME_SIZE];
  char m_NameNodeYes[CONVERSATION_NODE_NAME_SIZE];
  char m_NameNodeNo[CONVERSATION_NODE_NAME_SIZE];
  Int32 m_FinalSlot;
  Int16 m_NodeYes;
  Int16 m_NodeNo;
  Int32 m_Speech;
  Int32 m_SpeechY;
  Int32 m_SpeechN;
  void Clear();
};

class CConversationForPed {
public:
  // From the DWARF, as Android has it: m_Status's values
  enum {
    STATUS_INACTIVE,
    STATUS_PLAYER_SPEAKING,
    STATUS_PED_SPEAKING,
    STATUS_WAITINGFORINPUT,
  };

  Int32 m_FirstNode;
  Int32 m_CurrentNode;
  CPed *m_pPed;
  UInt32 m_LastChange;
  UInt32 m_LastTimeWeWereCloseEnough;
  Int32 m_Status;
  bool m_bEnabled;
  bool m_bSuppressSubtitles;
  void Clear(bool bDontClearNodes);
  void Update();
  bool IsPlayerInPositionForConversation(bool bRandomConversation);
};

class CConversations {
public:
  // the DWARF's anonymous enum in CConversations (conversations.h:96),
  // m_AwkwardSayStatus's values
  enum {
    AWKWARDSAY_INACTIVE,
    AWKWARDSAY_LOADING,
    AWKWARDSAY_PLAYING,
  };

  static CConversationNode m_aNodes[NUM_CONVERSATION_NODES];
  static CTempConversationNode m_aTempNodes[NUM_TEMP_CONVERSATION_NODES];
  static CConversationForPed m_aConversations[NUM_CONVERSATIONS];
  static bool m_bSettingUpConversation;
  static CPed *m_pSettingUpConversationPed;
  static Int32 m_SettingUpConversationNumNodes;
  static Int32 m_AwkwardSayStatus;
  static void Clear();
  static void Update();
  static void AwkwardSay(Int32 WhatToSay, CPed *pSpeakingPed);
  static void StartSettingUpConversation(CPed *pPed);
  static void DoneSettingUpConversation(bool bSuppressSubtitles);
  static void SetUpConversationNode(char *pName, char *pLinkYes, char *pLinkNo,
                                    Int32 Speech, Int32 SpeechY, Int32 SpeechN);
  static bool IsConversationAtNode(char *pName, CPed *pPed);
  static void RemoveConversationForPed(CPed *pPed);
  static CConversationForPed *FindFreeConversationSlot();
  static CConversationForPed *FindConversationForPed(CPed *pPed);
  static Int32 FindFreeNodeSlot();
  static bool IsPlayerInPositionForConversation(CPed *pPed,
                                                bool bRandomConversation);
  static void EnableConversation(CPed *pPed, bool bEnable);
  static Int32 GetConversationStatus(CPed *pPed);
  static bool IsConversationGoingOn();
};

class CPedToPlayerConversations {
public:
  // Android's, from the DWARF: an anonymous enum in the original's
  // CPedToPlayerConversations (conversations.h:139), m_State's values
  enum {
    P2PSTATE_INACTIVE,
    P2PSTATE_PEDHASOPENED,
    P2PSTATE_WAITINGFORFINALWORD,
    P2PSTATE_WAITINGTOFINISH,
  };

  static UInt32 m_State;
  static CPed *m_pPed;
  static UInt32 m_Topic;
  static UInt32 m_StartTime;
  static UInt32 m_TimeOfLastPlayerConversation;
  static bool m_bPositiveOpening;
  static bool m_bPositiveReply;
  static void Clear();
  static void Update();
  static void EndConversation();
};
