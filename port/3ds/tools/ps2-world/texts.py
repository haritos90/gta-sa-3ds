"""Conversion of GTA San Andreas GXT text tables from a PlayStation 2 disc.

Reads version 2 GXT archives across every language on the disc, remaps PlayStation 2
button tokens to PC controller action tokens, and fills missing menu and control keys
with concise port-authored wording in all five supported languages.
"""

import argparse
import re
import struct
import sys
import zlib
from pathlib import Path

GXT_VERSION = 4
GXT_BITS = 8
GXT_HEADER = struct.pack("<HH", GXT_VERSION, GXT_BITS)
MAX_TABLES = 200
MAX_TABLE_NAME = 7
MAX_TABLE_ENTRIES = 32767

LANGUAGES = ("AMERICAN", "FRENCH", "GERMAN", "ITALIAN", "SPANISH")

# Mapping from Latin-1 code points (0x80..0xFF) to single-byte GXT font codes.
_FOREIGN_TABLE = (
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0xB0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0xB1, 0, 0, 0, 0, 0, 0x5F, 0, 0, 0, 0, 0xAF,
    0x80, 0x81, 0x82, 0, 0x83, 0, 0x84, 0x85,
    0x86, 0x87, 0x88, 0x89, 0x8A, 0x8B, 0x8C, 0x8D,
    0, 0xAD, 0x8E, 0x8F, 0x90, 0, 0x91, 0,
    0, 0x92, 0x93, 0x94, 0x95, 0, 0, 0x96,
    0x97, 0x98, 0x99, 0, 0x9A, 0, 0x9B, 0x9C,
    0x9D, 0x9E, 0x9F, 0xA0, 0xA1, 0xA2, 0xA3, 0xA4,
    0, 0xAE, 0xA5, 0xA6, 0xA7, 0, 0xA8, 0,
    0, 0xA9, 0xAA, 0xAB, 0xAC, 0, 0, 0,
)

UNICODE_TO_GXT = {
    chr(0x80 + index): code
    for index, code in enumerate(_FOREIGN_TABLE)
    if code
}
GXT_TO_UNICODE = {
    code: chr(0x80 + index)
    for index, code in enumerate(_FOREIGN_TABLE)
    if code >= 0x80
}

# Controller action names registered by the engine for control key token lookup.
VALID_CONTROLLER_ACTIONS = frozenset({
    "CAMERA_CHANGE_VIEW_ALL_SITUATIONS",
    "CONVERSATION_NO",
    "CONVERSATION_YES",
    "GO_BACK",
    "GO_FORWARD",
    "GO_LEFT",
    "GO_RIGHT",
    "GROUP_CONTROL_BWD",
    "GROUP_CONTROL_FWD",
    "NETWORK_TALK",
    "PED_1RST_PERSON_LOOK_DOWN",
    "PED_1RST_PERSON_LOOK_LEFT",
    "PED_1RST_PERSON_LOOK_RIGHT",
    "PED_1RST_PERSON_LOOK_UP",
    "PED_ANSWER_PHONE",
    "PED_CENTER_CAMERA_BEHIND_PLAYER",
    "PED_CYCLE_TARGET_LEFT",
    "PED_CYCLE_TARGET_RIGHT",
    "PED_CYCLE_WEAPON_LEFT",
    "PED_CYCLE_WEAPON_RIGHT",
    "PED_DUCK",
    "PED_FIREWEAPON",
    "PED_FIREWEAPON_ALT",
    "PED_JUMPING",
    "PED_LOCK_TARGET",
    "PED_LOOKBEHIND",
    "PED_SNIPER_ZOOM_IN",
    "PED_SNIPER_ZOOM_OUT",
    "PED_SPRINT",
    "SHOW_MOUSE_POINTER_TOGGLE",
    "SNEAK_ABOUT",
    "SWITCH_DEBUG_CAM_ON",
    "TAKE_SCREEN_SHOT",
    "TOGGLE_DPAD",
    "TOGGLE_SUBMISSIONS",
    "VEHICLE_ACCELERATE",
    "VEHICLE_BRAKE",
    "VEHICLE_ENTER_EXIT",
    "VEHICLE_FIREWEAPON",
    "VEHICLE_FIREWEAPON_ALT",
    "VEHICLE_HANDBRAKE",
    "VEHICLE_HORN",
    "VEHICLE_LOOKBEHIND",
    "VEHICLE_LOOKLEFT",
    "VEHICLE_LOOKRIGHT",
    "VEHICLE_MOUSELOOK",
    "VEHICLE_RADIO_STATION_DOWN",
    "VEHICLE_RADIO_STATION_UP",
    "VEHICLE_STEERDOWN",
    "VEHICLE_STEERLEFT",
    "VEHICLE_STEERRIGHT",
    "VEHICLE_STEERUP",
    "VEHICLE_TURRETDOWN",
    "VEHICLE_TURRETLEFT",
    "VEHICLE_TURRETRIGHT",
    "VEHICLE_TURRETUP",
})

# Default PC controller action for each normalized PlayStation 2 button token.
# Uppercase ~A~ marks L3; lowercase ~a~ is a string placeholder and stays unchanged.
DEFAULT_BUTTON_ACTIONS = {
    "x": "PED_SPRINT",
    "o": "PED_FIREWEAPON",
    "t": "VEHICLE_ENTER_EXIT",
    "q": "PED_JUMPING",
    "u": "GO_FORWARD",
    "d": "GO_BACK",
    "<": "CONVERSATION_NO",
    ">": "CONVERSATION_YES",
    "k": "PED_ANSWER_PHONE",
    "m": "VEHICLE_LOOKLEFT",
    "A": "VEHICLE_HORN",
    "j": "PED_LOCK_TARGET",
    "v": "VEHICLE_LOOKRIGHT",
    "c": "TOGGLE_SUBMISSIONS",
}

# Raw three-byte PlayStation 2 button tokens that must be remapped.
PS2_BUTTON_TOKENS = frozenset({
    b"~x~", b"~X~", b"~o~", b"~O~", b"~t~", b"~T~", b"~q~", b"~Q~",
    b"~u~", b"~U~", b"~d~", b"~D~", b"~<~", b"~>~",
    b"~k~", b"~K~", b"~m~", b"~M~", b"~A~",
    b"~j~", b"~J~", b"~v~", b"~V~", b"~c~", b"~C~",
})

# Per-entry action overrides keyed by (table name, key CRC32) for overloaded buttons.
ENTRY_BUTTON_OVERRIDES = {
    ("BCRASH1", 0xE9C102BA): {"m": "PED_SNIPER_ZOOM_IN", "v": "PED_SNIPER_ZOOM_OUT"},
    ("BOAT", 0x1CE0A31A): {"x": "VEHICLE_ACCELERATE"},
    ("BOAT", 0x51C58D5D): {"<": "GO_LEFT", ">": "GO_RIGHT"},
    ("BOAT", 0x9A845154): {"x": "VEHICLE_ACCELERATE", "j": "VEHICLE_HANDBRAKE"},
    ("BOAT", 0x9DE9954D): {"j": "VEHICLE_HANDBRAKE"},
    ("BOAT", 0xB1A90297): {"q": "VEHICLE_BRAKE", "x": "VEHICLE_ACCELERATE"},
    ("BOAT", 0xB6C4C68E): {"q": "VEHICLE_BRAKE"},
    ("BOAT", 0xC1C3F618): {"x": "VEHICLE_ACCELERATE"},
    ("BOAT", 0xEAEEA5DB): {"x": "VEHICLE_ACCELERATE"},
    ("BS", 0x0B2AD20C): {"o": "PED_SPRINT"},
    ("BS", 0x74AFE4A9): {"x": "VEHICLE_ACCELERATE"},
    ("BS", 0x7C2DE29A): {"x": "VEHICLE_ENTER_EXIT"},
    ("BS", 0xE2497739): {"<": "GO_LEFT", ">": "GO_RIGHT"},
    ("BS", 0xEDA6B513): {"x": "VEHICLE_ACCELERATE"},
    ("BS", 0xFB1E3B69): {"q": "VEHICLE_BRAKE"},
    ("BS", 0xFDD5F982): {"q": "VEHICLE_BRAKE", "x": "VEHICLE_ACCELERATE"},
    ("BS", 0xFF9347DB): {"j": "VEHICLE_HANDBRAKE"},
    ("CASINO9", 0xB673699C): {"m": "PED_CYCLE_WEAPON_LEFT", "v": "PED_CYCLE_WEAPON_RIGHT"},
    ("CASINO9", 0xC174590A): {"A": "PED_DUCK"},
    ("DS", 0x229830B4): {"o": "PED_SPRINT"},
    ("DS", 0x25F5F4AD): {"<": "GO_LEFT"},
    ("DS", 0x52F2C43B): {">": "GO_RIGHT"},
    ("DS", 0x584564F2): {"q": "VEHICLE_BRAKE"},
    ("DS", 0x67A962A0): {"j": "VEHICLE_HANDBRAKE"},
    ("DS", 0x74FB7604): {"x": "VEHICLE_ACCELERATE"},
    ("DS", 0xB5AD5111): {"q": "VEHICLE_BRAKE", "x": "VEHICLE_ACCELERATE"},
    ("DS", 0xBCFCA517): {"x": "VEHICLE_ENTER_EXIT"},
    ("DS", 0xCBFB9581): {"<": "GO_LEFT", ">": "GO_RIGHT"},
    ("DSERT5", 0x15C94EAA): {"<": "GO_LEFT", ">": "GO_RIGHT"},
    ("DSERT5", 0x27464AFC): {"q": "VEHICLE_BRAKE"},
    ("DSERT5", 0x2A5B4A36): {"x": "VEHICLE_ACCELERATE"},
    ("DSERT5", 0x2D368E2F): {"x": "VEHICLE_ACCELERATE"},
    ("DSERT5", 0x34CA0743): {"q": "VEHICLE_BRAKE"},
    ("DSERT5", 0x43CD37D5): {"q": "VEHICLE_BRAKE", "x": "VEHICLE_ACCELERATE"},
    ("DSERT5", 0x44A0F3CC): {"x": "VEHICLE_ACCELERATE"},
    ("DSERT5", 0x62CE7E3C): {">": "GO_RIGHT"},
    ("DSERT5", 0x8BADDB09): {"x": "VEHICLE_ENTER_EXIT"},
    ("DSERT5", 0x95624885): {"x": "VEHICLE_ACCELERATE"},
    ("DSERT5", 0xADC356F9): {"x": "VEHICLE_ACCELERATE"},
    ("DSERT5", 0xB0949374): {"q": "VEHICLE_BRAKE"},
    ("DSERT5", 0xB3B5A3A1): {"k": "VEHICLE_FIREWEAPON_ALT"},
    ("DSERT5", 0xBA5D3173): {"x": "VEHICLE_ACCELERATE"},
    ("DSERT5", 0xBE4F1B46): {"q": "VEHICLE_BRAKE"},
    ("DSERT5", 0xC338EF03): {"x": "VEHICLE_ACCELERATE"},
    ("DSERT5", 0xC4B29337): {"k": "VEHICLE_FIREWEAPON_ALT"},
    ("DSERT5", 0xCDE36731): {"q": "VEHICLE_BRAKE"},
    ("DSERT5", 0xDAC4666F): {"q": "VEHICLE_BRAKE", "x": "VEHICLE_ACCELERATE"},
    ("DSERT5", 0xECBEF021): {"x": "VEHICLE_ACCELERATE"},
    ("DSERT5", 0xF51CA7B4): {"<": "GO_LEFT", ">": "GO_RIGHT"},
    ("DSERT5", 0xFBC72F86): {"<": "GO_LEFT"},
    ("DSERT5", 0xFCAAEB9F): {"o": "PED_SPRINT"},
    ("DSERT8", 0x025647FF): {"m": "PED_CYCLE_WEAPON_LEFT", "v": "PED_CYCLE_WEAPON_RIGHT"},
    ("DSERT8", 0x15938EE6): {"v": "GO_RIGHT"},
    ("DSERT8", 0x6294BE70): {"m": "GO_LEFT"},
    ("DSERT8", 0xFB9DEFCA): {"m": "PED_CYCLE_WEAPON_LEFT", "v": "PED_CYCLE_WEAPON_RIGHT"},
    ("DUAL", 0x177603E5): {"<": "GO_LEFT", ">": "GO_RIGHT"},
    ("DUAL", 0x60713373): {"<": "GO_LEFT", ">": "GO_RIGHT"},
    ("FARLIE2", 0x15480903): {"k": "VEHICLE_FIREWEAPON_ALT"},
    ("FARLIE2", 0xD29FA1B7): {"k": "VEHICLE_FIREWEAPON_ALT"},
    ("FIRETRK", 0x12CB2C31): {"k": "VEHICLE_FIREWEAPON_ALT"},
    ("FIRETRK", 0x39100C7A): {"k": "VEHICLE_HORN"},
    ("FIRETRK", 0x62A1D8BE): {"j": "PED_FIREWEAPON"},
    ("GRAV", 0x9CB3CD98): {"<": "GO_LEFT", ">": "GO_RIGHT"},
    ("HEIST5", 0x11EE7FF0): {"k": "PED_FIREWEAPON_ALT"},
    ("INTRO1", 0xCDC2CE10): {"k": "VEHICLE_FIREWEAPON_ALT"},
    ("LAFIN1", 0x2E177F69): {"k": "VEHICLE_FIREWEAPON_ALT"},
    ("LAFIN1", 0x400B7EBE): {"k": "PED_FIREWEAPON"},
    ("MAIN", 0x00F29315): {"j": "VEHICLE_HANDBRAKE"},
    ("MAIN", 0x02B42D4C): {"q": "VEHICLE_BRAKE"},
    ("MAIN", 0x0376477B): {"x": "VEHICLE_ACCELERATE"},
    ("MAIN", 0x095C8E0E): {"q": "TOGGLE_SUBMISSIONS"},
    ("MAIN", 0x0C9B6BE6): {"c": "PED_LOOKBEHIND"},
    ("MAIN", 0x0D5227FA): {"q": "TOGGLE_SUBMISSIONS"},
    ("MAIN", 0x0F6F7961): {"q": "TOGGLE_SUBMISSIONS"},
    ("MAIN", 0x0FD77604): {"v": "PED_CYCLE_WEAPON_RIGHT"},
    ("MAIN", 0x150A6D9F): {"<": "GO_LEFT", ">": "GO_RIGHT"},
    ("MAIN", 0x2281FC90): {"<": "GO_LEFT", ">": "GO_RIGHT"},
    ("MAIN", 0x23CCAF3C): {"x": "VEHICLE_ACCELERATE"},
    ("MAIN", 0x2ACDBA9D): {"k": "VEHICLE_ENTER_EXIT"},
    ("MAIN", 0x3011236F): {"q": "TOGGLE_SUBMISSIONS"},
    ("MAIN", 0x32050311): {"d": "GROUP_CONTROL_BWD", "u": "GROUP_CONTROL_FWD"},
    ("MAIN", 0x344EC8D5): {"<": "GO_LEFT", ">": "GO_RIGHT"},
    ("MAIN", 0x4349F843): {"d": "VEHICLE_STEERDOWN", "u": "VEHICLE_STEERUP"},
    ("MAIN", 0x44243C5A): {"d": "VEHICLE_STEERDOWN", "u": "VEHICLE_STEERUP"},
    ("MAIN", 0x4A01B3E8): {"t": "PED_ANSWER_PHONE"},
    ("MAIN", 0x4D2E14B4): {"A": "PED_DUCK"},
    ("MAIN", 0x53A65BB3): {"x": "VEHICLE_ACCELERATE"},
    ("MAIN", 0x566EABD1): {"k": "PED_CENTER_CAMERA_BEHIND_PLAYER"},
    ("MAIN", 0x5B8A63C4): {"x": "VEHICLE_ACCELERATE"},
    ("MAIN", 0x5BB97392): {"k": "PED_FIREWEAPON_ALT"},
    ("MAIN", 0x5D5756C6): {"q": "TOGGLE_SUBMISSIONS"},
    ("MAIN", 0x7098679A): {"k": "VEHICLE_HANDBRAKE"},
    ("MAIN", 0x7410FDEA): {"m": "PED_SNIPER_ZOOM_IN", "v": "PED_SNIPER_ZOOM_OUT"},
    ("MAIN", 0x86886BA7): {"j": "PED_FIREWEAPON"},
    ("MAIN", 0x9AD7AFE8): {"d": "GROUP_CONTROL_BWD", "u": "GROUP_CONTROL_FWD"},
    ("MAIN", 0x9DBA6BF1): {"m": "PED_CYCLE_WEAPON_LEFT", "v": "PED_CYCLE_WEAPON_RIGHT"},
    ("MAIN", 0x9F072B55): {"k": "PED_FIREWEAPON_ALT"},
    ("MAIN", 0x9F935AE6): {"j": "PED_FIREWEAPON"},
    ("MAIN", 0xA29109B9): {"k": "VEHICLE_ENTER_EXIT"},
    ("MAIN", 0xA5D7DA99): {"m": "PED_CYCLE_WEAPON_LEFT", "v": "PED_CYCLE_WEAPON_RIGHT"},
    ("MAIN", 0xAA2A5D76): {"d": "VEHICLE_STEERDOWN", "u": "VEHICLE_STEERUP"},
    ("MAIN", 0xAB0C52AB): {"u": "GROUP_CONTROL_FWD"},
    ("MAIN", 0xAD16DB21): {"q": "TOGGLE_SUBMISSIONS"},
    ("MAIN", 0xB860CAFD): {"d": "GROUP_CONTROL_BWD", "u": "GROUP_CONTROL_FWD"},
    ("MAIN", 0xBC5F9DFB): {"<": "GO_LEFT", ">": "GO_RIGHT"},
    ("MAIN", 0xBCE7FCE1): {"k": "PED_FIREWEAPON_ALT"},
    ("MAIN", 0xBE5FB0C7): {"<": "GO_LEFT", ">": "GO_RIGHT"},
    ("MAIN", 0xCD50440B): {"c": "PED_LOOKBEHIND"},
    ("MAIN", 0xD361AB29): {"A": "PED_DUCK"},
    ("MAIN", 0xD465264B): {"o": "PED_ANSWER_PHONE"},
    ("MAIN", 0xD5BD2E16): {"d": "GROUP_CONTROL_BWD", "u": "GROUP_CONTROL_FWD"},
    ("MAIN", 0xD79E532F): {"A": "VEHICLE_RADIO_STATION_UP"},
    ("MAIN", 0xDA40A9F9): {"<": "GO_LEFT", ">": "GO_RIGHT"},
    ("MAIN", 0xDB66A624): {"d": "GROUP_CONTROL_BWD", "u": "GROUP_CONTROL_FWD"},
    ("MAIN", 0xDC0B623D): {"d": "GROUP_CONTROL_BWD"},
    ("MAIN", 0xDD2D6DE0): {"d": "VEHICLE_STEERDOWN", "u": "VEHICLE_STEERUP"},
    ("MAIN", 0xDD345FBA): {"d": "GROUP_CONTROL_BWD", "u": "GROUP_CONTROL_FWD"},
    ("MAIN", 0xE0DFD4E9): {"k": "VEHICLE_FIREWEAPON_ALT"},
    ("MAIN", 0xE2042589): {"<": "GO_LEFT", ">": "GO_RIGHT"},
    ("MAIN", 0xEA455D2B): {"u": "GROUP_CONTROL_FWD"},
    ("MAIN", 0xED19AC50): {"k": "PED_FIREWEAPON_ALT"},
    ("MAIN", 0xEEFCF239): {"t": "VEHICLE_HANDBRAKE"},
    ("MAIN", 0xEF56D786): {"d": "VEHICLE_RADIO_STATION_DOWN", "u": "VEHICLE_RADIO_STATION_UP"},
    ("MAIN", 0xEFF758DE): {"q": "TOGGLE_SUBMISSIONS"},
    ("MAN_2", 0x9893F270): {"j": "VEHICLE_HANDBRAKE", "k": "VEHICLE_FIREWEAPON_ALT"},
    ("MAN_2", 0xB1CE841D): {"j": "VEHICLE_HANDBRAKE", "k": "VEHICLE_FIREWEAPON_ALT"},
    ("MAN_2", 0xC6C9B48B): {"j": "VEHICLE_HANDBRAKE"},
    ("OTB", 0xBED2EDC0): {"<": "GO_LEFT", ">": "GO_RIGHT"},
    ("QUARRY", 0x28721016): {"c": "PED_LOOKBEHIND"},
    ("RIOT4", 0x34345B20): {"k": "PED_FIREWEAPON"},
    ("RIOT4", 0x445EAFAF): {"k": "PED_FIREWEAPON"},
    ("RYDER3", 0x44B10AAB): {"k": "PED_FIREWEAPON"},
    ("SCRASH2", 0x05F65866): {"k": "PED_FIREWEAPON_ALT"},
    ("SCRASH2", 0x9B92CDC5): {"m": "PED_SNIPER_ZOOM_IN", "v": "PED_SNIPER_ZOOM_OUT"},
    ("SHTR", 0x2EA40236): {"<": "GO_LEFT", ">": "GO_RIGHT"},
    ("SMOKE4", 0x488C9922): {"k": "PED_FIREWEAPON_ALT"},
    ("SMOKE4", 0x4FE15D3B): {"k": "VEHICLE_FIREWEAPON_ALT"},
    ("SMOKE4", 0xD185C898): {"A": "PED_DUCK"},
    ("STEAL2", 0x2AF64031): {"k": "VEHICLE_FIREWEAPON_ALT", "x": "VEHICLE_ACCELERATE"},
    ("SWEET2", 0x2FDA51C5): {"k": "PED_FIREWEAPON_ALT"},
    ("SWEET2", 0xB1BEC466): {"A": "PED_DUCK"},
    ("SWEET2", 0xB6D3007F): {"m": "PED_CYCLE_WEAPON_LEFT", "v": "PED_CYCLE_WEAPON_RIGHT"},
    ("SWEET5", 0x7759D97A): {"A": "PED_DUCK"},
    ("SWEET6", 0x51064040): {"<": "GO_LEFT", ">": "GO_RIGHT"},
    ("SWEET6", 0xB865E575): {"q": "VEHICLE_BRAKE"},
    ("SWEET6", 0xCF62D5E3): {"x": "VEHICLE_ACCELERATE"},
    ("SWEET7", 0x04F5E15B): {"u": "GROUP_CONTROL_FWD"},
    ("SWEET7", 0x2F365B41): {"d": "GROUP_CONTROL_BWD", "u": "GROUP_CONTROL_FWD"},
    ("SWEET7", 0x58316BD7): {"d": "GROUP_CONTROL_BWD", "u": "GROUP_CONTROL_FWD"},
    ("SWEET7", 0x7471FC0D): {"d": "GROUP_CONTROL_BWD", "u": "GROUP_CONTROL_FWD"},
    ("SWEET7", 0x9A7F9D21): {"d": "GROUP_CONTROL_BWD", "u": "GROUP_CONTROL_FWD"},
    ("SWEET7", 0xC1383A6D): {"d": "GROUP_CONTROL_BWD", "u": "GROUP_CONTROL_FWD"},
    ("SYN1", 0x09059DB7): {"m": "PED_SNIPER_ZOOM_IN", "v": "PED_SNIPER_ZOOM_OUT"},
    ("TORENO1", 0x05443829): {"k": "VEHICLE_HANDBRAKE", "j": "VEHICLE_HANDBRAKE"},
    ("TORENO1", 0x20B2E3D8): {"j": "VEHICLE_HANDBRAKE"},
    ("TORENO1", 0x724308BF): {"t": "VEHICLE_HANDBRAKE", "j": "VEHICLE_HANDBRAKE"},
    ("VALET1", 0xD3A7A3E3): {"<": "GO_LEFT", ">": "GO_RIGHT"},
    ("WUZI1", 0x3EDE7380): {"<": "CONVERSATION_YES", ">": "CONVERSATION_NO"},
    ("ZERO2", 0x17009D37): {"k": "VEHICLE_FIREWEAPON_ALT"},
    ("ZERO2", 0x592D1582): {"q": "VEHICLE_BRAKE", "x": "VEHICLE_ACCELERATE"},
    ("ZERO4", 0x248E0ABA): {"x": "VEHICLE_ACCELERATE"},
    ("ZERO4", 0xE6C0FC4C): {"q": "VEHICLE_BRAKE"},
}

# Port-authored replacements for engine keys missing from PlayStation 2 GXT archives.
# Tuple order matches LANGUAGES: AMERICAN, FRENCH, GERMAN, ITALIAN, SPANISH.
PORT_TEXTS = {
    # Empty placeholders for PC-only credit rows absent from console discs.
    "CRED991": ("", "", "", "", ""),
    "CRED992": ("", "", "", "", ""),
    "CRED993": ("", "", "", "", ""),
    "CRED994": ("", "", "", "", ""),
    "CRED995": ("", "", "", "", ""),
    "CRED996": ("", "", "", "", ""),
    "CRED997": ("", "", "", "", ""),
    # User track audio menu entries and scan status messages.
    "FEA_AMS": (
        "AUTO TRACK SCAN",
        "SCAN AUTO PISTES",
        "AUTO-TITELSUCHE",
        "SCANSIONE AUTO",
        "ESCANEO AUTOMÁTICO",
    ),
    "FEA_MP3": (
        "CUSTOM TRACKS",
        "PISTES PERSO",
        "EIGENE MUSIK",
        "BRANI PERSONALI",
        "PISTAS PROPIAS",
    ),
    "FEA_MPM": (
        "PLAYBACK MODE",
        "MODE LECTURE",
        "WIEDERGABEMODUS",
        "MODO RIPRODUZIONE",
        "MODO REPRODUCCIÓN",
    ),
    "FEA_PR1": (
        "RADIO",
        "RADIO",
        "RADIO",
        "RADIO",
        "RADIO",
    ),
    "FEA_PR2": (
        "SHUFFLE",
        "ALÉATOIRE",
        "ZUFÄLLIG",
        "CASUALE",
        "ALEATORIO",
    ),
    "FEA_PR3": (
        "IN ORDER",
        "SÉQUENTIEL",
        "DER REIHE NACH",
        "IN SEQUENZA",
        "EN ORDEN",
    ),
    "FEA_SCF": (
        "CUSTOM TRACK SCAN FAILED",
        "ÉCHEC DU SCAN DES PISTES",
        "TITELSUCHE FEHLGESCHLAGEN",
        "SCANSIONE BRANI FALLITA",
        "FALLO AL ESCANEAR PISTAS",
    ),
    "FEA_SCN": (
        "SCAN CUSTOM TRACKS",
        "SCANNER LES PISTES",
        "EIGENE TITEL SUCHEN",
        "CERCA BRANI PERS.",
        "BUSCAR PISTAS PROPIAS",
    ),
    "FEA_SCS": (
        "CUSTOM TRACK SCAN COMPLETE",
        "SCAN DES PISTES TERMINÉ",
        "TITELSUCHE ABGESCHLOSSEN",
        "SCANSIONE BRANI COMPLETATA",
        "ESCANEO DE PISTAS COMPLETO",
    ),
    "FEA_SMP": (
        "SCANNING TRACKS...~n~~n~Cancel to stop.",
        "SCAN EN COURS...~n~~n~Annulez pour arrêter.",
        "SUCHE LÄUFT...~n~~n~Zum Abbrechen zurück.",
        "SCANSIONE IN CORSO...~n~~n~Annulla per fermare.",
        "ESCANEANDO PISTAS...~n~~n~Cancela para detener.",
    ),
    "FEA_SUB": (
        "Add audio files to your User Tracks folder to play custom music.",
        "Ajoutez vos fichiers audio dans User Tracks pour jouer votre musique.",
        "Lege Audiodateien in User Tracks ab, um eigene Musik zu hören.",
        "Aggiungi file audio in User Tracks per ascoltare la tua musica.",
        "Añade archivos de audio en User Tracks para oír tu música.",
    ),
    "FEA_TIT": (
        "Custom Track Settings",
        "Options pistes perso",
        "Eigene Musik",
        "Opzioni brani pers.",
        "Opciones de pistas",
    ),
    # Controller, keyboard, mouse, and save dialog menu entries.
    "FECSTAR": ("NUM *", "PAV *", "NUM *", "NUM *", "NUM *"),
    "FEC_ANS": ("Action", "Action", "Aktion", "Azione", "Acción"),
    "FEC_AST": ("*", "*", "*", "*", "*"),
    "FEC_BSP": ("BKSP", "RETOUR", "RÜCK", "BKSP", "RETRO"),
    "FEC_CLK": ("CAPS", "VERR MAJ", "FESTST.", "BLOC MAI.", "BLOQ MAY."),
    "FEC_CON": ("Reply - No", "Réponse - Non", "Antwort - Nein", "Risposta - No", "Responder - No"),
    "FEC_COY": ("Reply - Yes", "Réponse - Oui", "Antwort - Ja", "Risposta - Sì", "Responder - Sí"),
    "FEC_DLL": ("DEL", "SUPPR", "ENTF", "CANC", "SUPR"),
    "FEC_DOT": ("NUM .", "PAV .", "NUM .", "NUM .", "NUM ."),
    "FEC_DWA": ("DOWN", "BAS", "UNTEN", "GIÙ", "ABAJO"),
    "FEC_END": ("END", "FIN", "ENDE", "FINE", "FIN"),
    "FEC_ER2": (
        "Some vehicle controls are now unbound. Assign every required action.~n~Return to continue.",
        "Des commandes véhicule ne sont plus assignées. Vérifiez-les.~n~Retour pour continuer.",
        "Einige Fahrzeug-Aktionen sind nicht belegt. Bitte alle zuweisen.~n~Zurück zum Fortfahren.",
        "Alcuni comandi veicolo non sono assegnati. Controllali tutti.~n~Indietro per continuare.",
        "Faltan controles de vehículo por asignar. Revísalos todos.~n~Atrás para continuar.",
    ),
    "FEC_ER3": (
        "Some on-foot controls are now unbound. Assign every required action.~n~Return to continue.",
        "Des commandes à pied ne sont plus assignées. Vérifiez-les.~n~Retour pour continuer.",
        "Einige Fuß-Aktionen sind nicht belegt. Bitte alle zuweisen.~n~Zurück zum Fortfahren.",
        "Alcuni comandi a piedi non sono assegnati. Controllali tutti.~n~Indietro per continuare.",
        "Faltan controles a pie por asignar. Revísalos todos.~n~Atrás para continuar.",
    ),
    "FEC_ERI": (
        "One or more controls are unassigned. Bind every required action.~n~Return to continue.",
        "Au moins une commande est vide. Assignez chaque action.~n~Retour pour continuer.",
        "Mindestens eine Aktion ist unbelegt. Bitte alle zuweisen.~n~Zurück zum Fortfahren.",
        "Almeno un comando non è assegnato. Imposta ogni azione.~n~Indietro per continuare.",
        "Hay controles sin asignar. Configura todas las acciones.~n~Atrás para continuar.",
    ),
    "FEC_ETR": ("NUM ENT", "PAV ENT", "NUM EING", "NUM INV", "NUM ENT"),
    "FEC_FIA": ("Alt Fire", "Tir alt.", "Sek. Feuer", "Fuoco alt.", "Fuego alt."),
    "FEC_FNC": ("F~1~", "F~1~", "F~1~", "F~1~", "F~1~"),
    "FEC_FWS": ("NUM /", "PAV /", "NUM /", "NUM /", "NUM /"),
    "FEC_GPB": ("Group Back", "Groupe arr.", "Gruppe zurück", "Gruppo ind.", "Grupo atrás"),
    "FEC_GPF": ("Group Ahead", "Groupe av.", "Gruppe vor", "Gruppo av.", "Grupo adel."),
    "FEC_HME": ("HOME", "DÉBUT", "POS1", "INIZIO", "INICIO"),
    "FEC_HRN": ("Horn", "Klaxon", "Hupe", "Clacson", "Claxon"),
    "FEC_IRT": ("INS", "INSER", "EINFG", "INS", "INS"),
    "FEC_IVV": (
        "INVERT VERTICAL AIM",
        "INVERSER AXE VERTICAL",
        "VERTIKAL UMKEHREN",
        "INVERTI ASSE VERT.",
        "INVERTIR EJE VERT.",
    ),
    "FEC_JBO": ("BTN ~1~", "BTN ~1~", "TASTE ~1~", "TASTO ~1~", "BOT. ~1~"),
    "FEC_LAL": ("L-ALT", "ALT G", "ALT L", "ALT SX", "ALT IZQ"),
    "FEC_LBC": (
        "Hold Look Left and Look Right.",
        "Maintenez Regarder G et D.",
        "Links- und Rechtsblick halten.",
        "Tieni Guarda SX e DX.",
        "Mantén Mirar izq. y der.",
    ),
    "FEC_LCT": ("L-CTRL", "CTRL G", "STRG L", "CTRL SX", "CTRL IZQ"),
    "FEC_LFA": ("LEFT", "GAUCHE", "LINKS", "SINISTRA", "IZQUIERDA"),
    "FEC_LSF": ("L-SHIFT", "MAJ G", "UMSCH L", "MAIUSC SX", "MAYÚS IZQ"),
    "FEC_LUN": (
        "Could not load save data. The file appears damaged.",
        "Chargement impossible. La sauvegarde est endommagée.",
        "Laden fehlgeschlagen. Der Spielstand ist beschädigt.",
        "Caricamento fallito. Il salvataggio è danneggiato.",
        "Error al cargar. La partida está dañada.",
    ),
    "FEC_LWD": ("L-META", "MÉTA G", "META L", "META SX", "META IZQ"),
    "FEC_MIN": ("NUM -", "PAV -", "NUM -", "NUM -", "NUM -"),
    "FEC_MSH": (
        "AIM SENSITIVITY",
        "SENSIBILITÉ VISÉE",
        "EMPFINDLICHKEIT",
        "SENSIBILITÀ MIRA",
        "SENSIBILIDAD",
    ),
    "FEC_MSL": ("L-CLICK", "CLIC G", "LINKSKL.", "CLIC SX", "CLIC IZQ"),
    "FEC_MSM": ("M-CLICK", "CLIC M", "MITTELKL.", "CLIC C", "CLIC MED"),
    "FEC_MSR": ("R-CLICK", "CLIC D", "RECHTSKL.", "CLIC DX", "CLIC DER"),
    "FEC_NLK": ("NUM LK", "VERR NUM", "NUM", "BLOC NUM", "BLOQ NUM"),
    "FEC_NMN": ("NUM ~1~", "PAV ~1~", "NUM ~1~", "NUM ~1~", "NUM ~1~"),
    "FEC_OKK": ("OK", "OK", "OK", "OK", "OK"),
    "FEC_PDW": ("Walk", "Marcher", "Gehen", "Cammina", "Caminar"),
    "FEC_PGD": ("PG DN", "PG BAS", "BILD AB", "PG GIÙ", "AV PÁG"),
    "FEC_PGU": ("PG UP", "PG HAUT", "BILD AUF", "PG SU", "RE PÁG"),
    "FEC_PLD": ("Pitch Up", "Cabrer", "Nase hoch", "Cabra", "Elevar"),
    "FEC_PLS": ("NUM +", "PAV +", "NUM +", "NUM +", "NUM +"),
    "FEC_PLU": ("Pitch Down", "Piquer", "Nase runter", "Picchia", "Bajar"),
    "FEC_PSB": ("PAUSE", "PAUSE", "PAUSE", "PAUSA", "PAUSA"),
    "FEC_QUE": ("???", "???", "???", "???", "???"),
    "FEC_RAL": ("R-ALT", "ALT D", "ALT R", "ALT DX", "ALT DER"),
    "FEC_RCT": ("R-CTRL", "CTRL D", "STRG R", "CTRL DX", "CTRL DER"),
    "FEC_RFA": ("RIGHT", "DROITE", "RECHTS", "DESTRA", "DERECHA"),
    "FEC_RSF": ("R-SHIFT", "MAJ D", "UMSCH R", "MAIUSC DX", "MAYÚS DER"),
    "FEC_RTN": ("ENTER", "ENTRÉE", "EINGABE", "INVIO", "ENTRAR"),
    "FEC_RTS": ("Next Track", "Piste suiv.", "Nächster Titel", "Brano succ.", "Sig. pista"),
    "FEC_RWD": ("R-META", "MÉTA D", "META R", "META DX", "META DER"),
    "FEC_SFT": ("SHIFT", "MAJ", "UMSCH", "MAIUSC", "MAYÚS"),
    "FEC_SLC": (
        "Corrupted save file",
        "Sauvegarde corrompue",
        "Beschädigter Spielstand",
        "Salvataggio corrotto",
        "Partida dañada",
    ),
    "FEC_SLK": ("SCR LK", "ARR DÉF", "ROLLEN", "BLOC SC.", "BLOQ DES."),
    "FEC_SPC": ("SPACE", "ESPACE", "LEER", "SPAZIO", "ESPACIO"),
    "FEC_SVU": (
        "Could not save game.",
        "Échec de la sauvegarde.",
        "Speichern fehlgeschlagen.",
        "Salvataggio fallito.",
        "No se pudo guardar.",
    ),
    "FEC_TAB": ("TAB", "TAB", "TAB", "TAB", "TAB"),
    "FEC_TFD": ("Special Down", "Spécial bas", "Spezial ab", "Speciale giù", "Especial abajo"),
    "FEC_TFU": ("Special Up", "Spécial haut", "Spezial auf", "Speciale su", "Especial arriba"),
    "FEC_UPA": ("UP", "HAUT", "OBEN", "SU", "ARRIBA"),
    "FEC_VML": ("Free Look", "Vue libre", "Freie Sicht", "Vista libera", "Vista libre"),
    "FEC_WRC": ("MENU KEY", "TOUCHE MENU", "MENÜTASTE", "TASTO MENU", "TECLA MENÚ"),
    # Display, graphics quality, and photo gallery option labels.
    "FED_AAS": ("ANTIALIASING", "ANTICRÉNELAGE", "KANTENGLÄTTUNG", "ANTIALIASING", "SUAVIZADO"),
    "FED_FXH": ("HIGH", "ÉLEVÉ", "HOCH", "ALTO", "ALTO"),
    "FED_FXL": ("LOW", "BAS", "NIEDRIG", "BASSO", "BAJO"),
    "FED_FXM": ("MEDIUM", "MOYEN", "MITTEL", "MEDIO", "MEDIO"),
    "FED_FXQ": ("EFFECTS DETAIL", "QUALITÉ EFFETS", "EFFEKTDETAILS", "QUALITÀ EFFETTI", "CALIDAD EFECTOS"),
    "FED_FXV": ("VERY HIGH", "TRÈS ÉLEVÉ", "SEHR HOCH", "MOLTO ALTO", "MUY ALTO"),
    "FED_GLS": ("SAVE PHOTOS", "GARDER PHOTOS", "FOTOS SPEICHERN", "SALVA FOTO", "GUARDAR FOTOS"),
    "FED_MIP": ("MIPMAPPING", "MIPMAPPING", "MIPMAPPING", "MIPMAPPING", "MIPMAPPING"),
    "FED_RDP": (
        "Reset these options to their defaults?",
        "Réinitialiser ces options par défaut ?",
        "Einstellungen auf Standard zurücksetzen?",
        "Ripristinare i valori predefiniti?",
        "¿Restaurar los ajustes predeterminados?",
    ),
    "FED_RES": ("RESOLUTION", "RÉSOLUTION", "AUFLÖSUNG", "RISOLUZIONE", "RESOLUCIÓN"),
    # Pause and map screen footer navigation hint strings.
    "FEH_BPO": (
        "CONFIRM - BACK",
        "VALIDER - RETOUR",
        "BESTÄTIGEN - ZURÜCK",
        "CONFERMA - INDIETRO",
        "CONFIRMAR - ATRÁS",
    ),
    "FEH_JMP": (
        "CONFIRM - OPEN MENU",
        "VALIDER - OUVRIR",
        "BESTÄTIGEN - ÖFFNEN",
        "CONFERMA - APRI",
        "CONFIRMAR - ABRIR",
    ),
    "FEH_MPB": (
        "UP/DOWN - SELECT~n~CONFIRM - TOGGLE",
        "HAUT/BAS - CHOISIR~n~VALIDER - BASCULER",
        "OBEN/UNTEN - WÄHLEN~n~BESTÄTIGEN - ÄNDERN",
        "SU/GIÙ - SCEGLI~n~CONFERMA - CAMBIA",
        "ARRIBA/ABAJO - ELEGIR~n~CONFIRMAR - CAMBIAR",
    ),
    "FEH_MPH": (
        "MOVE - PAN MAP~n~ZOOM IN/OUT~n~LEGEND / TARGET / BLIPS~n~BACK - RETURN",
        "BOUGER - CARTE~n~ZOOM +/-~n~LÉGENDE / CIBLE / ICÔNES~n~RETOUR - QUITTER",
        "BEWEGEN - KARTE~n~ZOOM +/-~n~LEGENDE / ZIEL / SYMBOLE~n~ZURÜCK",
        "MUOVI - MAPPA~n~ZOOM +/-~n~LEGENDA / META / ICONE~n~INDIETRO",
        "MOVER - MAPA~n~ZOOM +/-~n~LEYENDA / MARCA / ICONOS~n~ATRÁS",
    ),
    "FEH_SNC": (
        "CONFIRM - SCAN TRACKS",
        "VALIDER - SCANNER",
        "BESTÄTIGEN - SUCHEN",
        "CONFERMA - SCANSIONA",
        "CONFIRMAR - ESCANEAR",
    ),
    "FEH_SSA": (
        "UP/DOWN - SCROLL~n~SAVE STATS",
        "HAUT/BAS - DÉFILER~n~SAUVER STATS",
        "OBEN/UNTEN - SCROLLEN~n~STATS SPEICHERN",
        "SU/GIÙ - SCORRI~n~SALVA STATS",
        "ARRIBA/ABAJO - MOVER~n~GUARDAR STATS",
    ),
    # Joypad axis inversion and controller setup menu labels.
    "FEJ_INA": ("INVERT LEFT STICK", "INV. STICK GAUCHE", "LINKEN STICK UMK.", "INV. STICK SX", "INV. STICK IZQ."),
    "FEJ_INX": ("INVERT LEFT X", "INV. STICK G X", "LINKS X UMKEHREN", "INV. STICK SX X", "INV. IZQ. X"),
    "FEJ_INY": ("INVERT LEFT Y", "INV. STICK G Y", "LINKS Y UMKEHREN", "INV. STICK SX Y", "INV. IZQ. Y"),
    "FEJ_RNA": ("INVERT RIGHT STICK", "INV. STICK DROIT", "RECHTEN STICK UMK.", "INV. STICK DX", "INV. STICK DER."),
    "FEJ_RNX": ("INVERT RIGHT X", "INV. STICK D X", "RECHTS X UMKEHREN", "INV. STICK DX X", "INV. DER. X"),
    "FEJ_RNY": ("INVERT RIGHT Y", "INV. STICK D Y", "RECHTS Y UMKEHREN", "INV. STICK DX Y", "INV. DER. Y"),
    "FEJ_TIT": ("Pad Settings", "Manette", "Controller", "Controller", "Mando"),
    # Display, save confirmation, control binding, and pause menu strings.
    "FEM_FRM": ("FRAME LIMIT", "LIMITE FPS", "FRAMELIMIT", "LIMITE FPS", "LÍMITE FPS"),
    "FEM_LOD": ("VIEW DISTANCE", "DISTANCE VUE", "SICHTWEITE", "DISTANZA VISIVA", "DIST. VISIÓN"),
    "FEM_MM": ("Main Menu", "Menu principal", "Hauptmenü", "Menu principale", "Menú principal"),
    "FEQ_SRE": (
        "Quit now? Unsaved progress will be lost.",
        "Quitter maintenant ? Les progrès non sauvés seront perdus.",
        "Wirklich beenden? Ungespeicherter Fortschritt geht verloren.",
        "Uscire ora? I progressi non salvati andranno persi.",
        "¿Salir ahora? Se perderá el progreso sin guardar.",
    ),
    "FEQ_SRW": (
        "Exit the game now?",
        "Quitter le jeu ?",
        "Spiel jetzt beenden?",
        "Vuoi uscire dal gioco?",
        "¿Salir del juego?",
    ),
    "FESZ_QQ": (
        "Start a fresh game now?",
        "Commencer une nouvelle partie ?",
        "Ein neues Spiel beginnen?",
        "Iniziare una nuova partita?",
        "¿Empezar una partida nueva?",
    ),
    "FES_CMI": ("LAST MISSION", "DERNIÈRE MISSION", "LETZTE MISSION", "ULTIMA MISSIONE", "ÚLTIMA MISIÓN"),
    "FES_DAT": ("DATE", "DATE", "DATUM", "DATA", "FECHA"),
    "FES_LCG": (
        "Load this saved game?",
        "Charger cette sauvegarde ?",
        "Diesen Spielstand laden?",
        "Caricare questo salvataggio?",
        "¿Cargar esta partida?",
    ),
    "FET_APP": (
        "CONFIRM - APPLY CHANGE",
        "VALIDER - APPLIQUER",
        "BESTÄTIGEN - ÜBERNEHMEN",
        "CONFERMA - APPLICA",
        "CONFIRMAR - APLICAR",
    ),
    "FET_CIG": (
        "CLEAR - UNBIND~n~CONFIRM - REBIND",
        "EFFACER - VIDER~n~VALIDER - ASSIGNER",
        "LÖSCHEN - LEEREN~n~BESTÄTIGEN - BELEGEN",
        "CANCELLA - LIBERA~n~CONFERMA - ASSEGNA",
        "BORRAR - LIMPIAR~n~CONFIRMAR - ASIGNAR",
    ),
    "FET_CTL": ("Controls", "Commandes", "Steuerung", "Comandi", "Controles"),
    "FET_DEF": ("Reset Defaults", "Par défaut", "Standardwerte", "Valori predefiniti", "Predeterminados"),
    "FET_EIG": (
        "THIS ACTION CANNOT BE CHANGED",
        "ACTION NON MODIFIABLE",
        "AKTION NICHT ÄNDERBAR",
        "AZIONE NON MODIFICABILE",
        "NO SE PUEDE CAMBIAR",
    ),
    "FET_HRD": (
        "DEFAULTS RESTORED",
        "VALEURS PAR DÉFAUT",
        "STANDARD WIEDERHERGESTELLT",
        "PREDEFINITI RIPRISTINATI",
        "AJUSTES RESTAURADOS",
    ),
    "FET_MFL": ("MOUSE FLIGHT", "VOL À LA SOURIS", "MAUSFLUG", "VOLO CON MOUSE", "VUELO CON RATÓN"),
    "FET_MIG": (
        "LEFT / RIGHT - ADJUST",
        "GAUCHE / DROITE - RÉGLER",
        "LINKS / RECHTS - ANPASSEN",
        "SINISTRA / DESTRA - REGOLA",
        "IZQ. / DER. - AJUSTAR",
    ),
    "FET_MST": ("MOUSE STEERING", "DIRECTION SOURIS", "MAUSLENKUNG", "STERZO MOUSE", "GIRO CON RATÓN"),
    "FET_OPT": ("Options", "Options", "Optionen", "Opzioni", "Opciones"),
    "FET_PAU": ("Paused", "Pause", "Pause", "Pausa", "Pausa"),
    "FET_QG": ("Quit", "Quitter", "Beenden", "Esci", "Salir"),
    "FET_RIG": (
        "PRESS NEW INPUT~n~BACK - CANCEL",
        "CHOISISSEZ UNE TOUCHE~n~RETOUR - ANNULER",
        "NEUE EINGABE DRÜCKEN~n~ZURÜCK - ABBRUCH",
        "PREMI NUOVO TASTO~n~INDIETRO - ANNULLA",
        "PULSA NUEVO CONTROL~n~ATRÁS - CANCELAR",
    ),
    "FET_RSO": (
        "PREVIOUS SETTING KEPT",
        "RÉGLAGE PRÉCÉDENT GARDÉ",
        "VORHERIGER WERT BEHALTEN",
        "VALORE PRECEDENTE MANTENUTO",
        "AJUSTE ANTERIOR CONSERVADO",
    ),
    "FET_STS": (
        "STATS EXPORTED TO STATS.HTML",
        "STATS SAUVÉES DANS STATS.HTML",
        "STATS IN STATS.HTML GESPEICHERT",
        "STATS SALVATE IN STATS.HTML",
        "ESTADÍSTICAS GUARDADAS",
    ),
    # Mission pack, media, replay, and platform startup messages.
    "NO_PAK": (
        "Mission pack missing.~n~~n~Check the pack files.~n~~n~Confirm to begin a standard game.",
        "Pack de missions absent.~n~~n~Vérifiez les fichiers.~n~~n~Validez pour une partie standard.",
        "Missionspaket fehlt.~n~~n~Dateien prüfen.~n~~n~Bestätigen für ein Standardspiel.",
        "Pacchetto missioni assente.~n~~n~Controlla i file.~n~~n~Conferma per una partita standard.",
        "Falta el paquete de misiones.~n~~n~Revisa los archivos.~n~~n~Confirma para partida estándar.",
    ),
    "NO_PCCD": (
        "Game data media not found. Cancel to close.",
        "Données de jeu introuvables. Annulez pour fermer.",
        "Spieldaten nicht gefunden. Abbrechen zum Beenden.",
        "Dati di gioco non trovati. Annulla per uscire.",
        "Datos del juego no encontrados. Cancela para salir.",
    ),
    "REPLAY": ("REPLAY", "REDIFFUSION", "WIEDERHOLUNG", "REPLAY", "REPETICIÓN"),
    "WIN_95": (
        "Unsupported operating system version.",
        "Système d'exploitation non pris en charge.",
        "Betriebssystem wird nicht unterstützt.",
        "Sistema operativo non supportato.",
        "Sistema operativo no compatible.",
    ),
    "WIN_DX": (
        "Graphics runtime version is too old.",
        "Version du pilote graphique trop ancienne.",
        "Grafik-Laufzeit ist zu alt.",
        "Versione runtime grafico non supportata.",
        "Versión de gráficos no compatible.",
    ),
    "WIN_NSC": (
        "No audio output device detected.",
        "Aucun périphérique audio détecté.",
        "Kein Audiogerät gefunden.",
        "Nessun dispositivo audio rilevato.",
        "No se detectó dispositivo de audio.",
    ),
    "WIN_TTL": (
        "GTA: San Andreas",
        "GTA: San Andreas",
        "GTA: San Andreas",
        "GTA: San Andreas",
        "GTA: San Andreas",
    ),
}

_TILDE_TOKEN_RE = re.compile(rb"~[^~]*~")
_ACTION_FOLLOW_RE = re.compile(rb"~([^~]+)~")


class TextError(Exception):
    """Raised when a GXT archive or text entry is invalid or cannot be encoded."""


def gxt_hash(key):
    """Return the uppercase CRC32 hash used by GTA San Andreas GXT tables."""
    return zlib.crc32(key.upper().encode("ascii")) ^ 0xFFFFFFFF


def encode_gxt_text(text):
    """Encode a Unicode string into single-byte GTA San Andreas GXT characters."""
    out = bytearray()
    for char in text:
        code = ord(char)
        if 0x20 <= code <= 0x7E:
            out.append(code)
        elif char in UNICODE_TO_GXT:
            out.append(UNICODE_TO_GXT[char])
        else:
            raise TextError(f"character {char!r} (U+{code:04X}) has no GXT encoding")
    return bytes(out)


def decode_gxt_text(data):
    """Decode single-byte GXT text bytes into a readable Unicode string."""
    chars = []
    for byte in data:
        if byte < 0x80:
            chars.append(chr(byte))
        elif byte in GXT_TO_UNICODE:
            chars.append(GXT_TO_UNICODE[byte])
        else:
            chars.append(f"\\x{byte:02x}")
    return "".join(chars)


def read_gxt(data):
    """Parse a version 2 GXT binary into (header_bytes, ordered tables dict)."""
    if len(data) < 8:
        raise TextError("GXT data is too short")
    if data[:4] == b"TABL":
        header = b""
        pos = 0
    else:
        header = data[:4]
        version, bits = struct.unpack_from("<HH", header, 0)
        if version != GXT_VERSION or bits != GXT_BITS:
            raise TextError(f"unsupported GXT header version={version} bits={bits}")
        pos = 4

    if len(data) < pos + 8:
        raise TextError("GXT TABL header is truncated")
    if data[pos : pos + 4] != b"TABL":
        raise TextError(f"expected TABL chunk at offset {pos}")
    tabl_size = struct.unpack_from("<I", data, pos + 4)[0]
    if tabl_size % 12 != 0:
        raise TextError(f"TABL size {tabl_size} is not a multiple of 12")
    table_count = tabl_size // 12
    if table_count > MAX_TABLES:
        raise TextError(f"GXT table count {table_count} exceeds engine limit {MAX_TABLES}")
    tabl_end = pos + 8 + tabl_size
    if tabl_end > len(data):
        raise TextError("TABL chunk exceeds file length")

    tables = {}
    for index in range(table_count):
        raw_name, offset = struct.unpack_from("<8sI", data, pos + 8 + 12 * index)
        try:
            name = raw_name.split(b"\0", 1)[0].decode("ascii")
        except UnicodeDecodeError:
            raise TextError(f"non-ASCII table name in TABL entry {index}") from None
        if not name or len(name) > MAX_TABLE_NAME:
            raise TextError(f"invalid table name {name!r} in TABL entry {index}")
        if name in tables:
            raise TextError(f"duplicate TABL entry {name!r}")
        if offset < tabl_end:
            raise TextError(f"table {name} offset {offset} overlaps TABL ending at {tabl_end}")
        cursor = offset
        if name != "MAIN":
            if cursor + 8 > len(data):
                raise TextError(f"table {name} header exceeds file length")
            try:
                check_name = data[cursor : cursor + 8].split(b"\0", 1)[0].decode("ascii")
            except UnicodeDecodeError:
                raise TextError(f"non-ASCII table header for {name} at {cursor}") from None
            if check_name != name:
                raise TextError(f"table header {check_name!r} does not match TABL entry {name!r}")
            cursor += 8

        if cursor + 8 > len(data):
            raise TextError(f"table {name} TKEY header exceeds file length")
        if data[cursor : cursor + 4] != b"TKEY":
            raise TextError(f"expected TKEY chunk for table {name} at {cursor}")
        tkey_size = struct.unpack_from("<I", data, cursor + 4)[0]
        if tkey_size % 8 != 0:
            raise TextError(f"table {name} TKEY size {tkey_size} is not a multiple of 8")
        if tkey_size // 8 > MAX_TABLE_ENTRIES:
            raise TextError(
                f"GXT table {name} entry count {tkey_size // 8} exceeds engine limit {MAX_TABLE_ENTRIES}"
            )
        tkey_start = cursor + 8
        tkey_end = tkey_start + tkey_size
        if tkey_end + 8 > len(data):
            raise TextError(f"table {name} TKEY exceeds file length")

        if data[tkey_end : tkey_end + 4] != b"TDAT":
            raise TextError(f"expected TDAT chunk for table {name} at {tkey_end}")
        tdat_size = struct.unpack_from("<I", data, tkey_end + 4)[0]
        tdat_start = tkey_end + 8
        tdat_end = tdat_start + tdat_size
        if tdat_end > len(data):
            raise TextError(f"table {name} TDAT exceeds file length")

        entries = {}
        for value_offset, key_crc in struct.iter_unpack("<II", data[tkey_start:tkey_end]):
            if key_crc in entries:
                raise TextError(f"duplicate TKEY hash {key_crc:08X} in table {name}")
            abs_start = tdat_start + value_offset
            if abs_start >= tdat_end:
                raise TextError(f"string offset out of bounds in table {name} for key {key_crc:08X}")
            try:
                abs_end = data.index(b"\0", abs_start, tdat_end)
            except ValueError:
                raise TextError(f"unterminated string in table {name} for key {key_crc:08X}") from None
            entries[key_crc] = data[abs_start:abs_end]
        tables[name] = entries

    if "MAIN" not in tables:
        raise TextError("GXT archive has no MAIN table")
    return header, tables


def write_gxt(tables, header=GXT_HEADER):
    """Serialize ordered GXT tables into a version 2 binary with sorted TKEY hashes."""
    if "MAIN" not in tables:
        raise TextError("cannot write GXT without MAIN table")
    if len(tables) > MAX_TABLES:
        raise TextError(f"GXT table count {len(tables)} exceeds engine limit {MAX_TABLES}")

    # Engine startup reads MAIN sequentially after TABL, so MAIN must come first.
    ordered_names = ["MAIN"] + [name for name in tables if name != "MAIN"]
    for name in ordered_names:
        try:
            encoded_name = name.encode("ascii")
        except UnicodeEncodeError:
            raise TextError(f"non-ASCII GXT table name {name!r}") from None
        if not encoded_name or len(encoded_name) > MAX_TABLE_NAME or b"\0" in encoded_name:
            raise TextError(f"invalid GXT table name {name!r}")

    tabl_chunk_size = 8 + 12 * len(ordered_names)
    base_offset = len(header) + tabl_chunk_size
    body = bytearray()
    tabl_entries = []

    for name in ordered_names:
        # Align each table start to four bytes so offsets match disc archives.
        pad = (-len(body)) & 3
        if pad:
            body.extend(b"\0" * pad)
        table_offset = base_offset + len(body)
        raw_name = name.encode("ascii").ljust(8, b"\0")
        tabl_entries.append(struct.pack("<8sI", raw_name, table_offset))

        if name != "MAIN":
            body.extend(raw_name)

        entries = tables[name]
        if len(entries) > MAX_TABLE_ENTRIES:
            raise TextError(
                f"GXT table {name} entry count {len(entries)} exceeds engine limit {MAX_TABLE_ENTRIES}"
            )
        tkey = bytearray()
        tdat = bytearray()
        for key_crc, value in sorted(entries.items()):
            if not (0 <= key_crc <= 0xFFFFFFFF):
                raise TextError(f"invalid GXT key hash {key_crc!r}")
            if b"\0" in value:
                raise TextError(f"embedded NUL byte in {name}:{key_crc:08X}")
            tkey.extend(struct.pack("<II", len(tdat), key_crc))
            tdat.extend(value)
            tdat.append(0)

        body.extend(b"TKEY")
        body.extend(struct.pack("<I", len(tkey)))
        body.extend(tkey)
        body.extend(b"TDAT")
        body.extend(struct.pack("<I", len(tdat)))
        body.extend(tdat)

    out = bytearray(header)
    out.extend(b"TABL")
    out.extend(struct.pack("<I", 12 * len(ordered_names)))
    for entry in tabl_entries:
        out.extend(entry)
    out.extend(body)
    return bytes(out)


def _normalize_button(token_bytes):
    """Normalize a raw three-byte button token, keeping uppercase ~A~ distinct."""
    char = chr(token_bytes[1])
    return "A" if char == "A" else char.lower()


def _match_action_follow(tok, value, offset):
    """Classify the token following ~k~ or ~K~ as valid, unknown, or separate."""
    follow = _ACTION_FOLLOW_RE.match(value, offset)
    if not follow:
        return None
    name_bytes = follow.group(1)
    action_name = name_bytes.decode("latin1")
    if action_name in VALID_CONTROLLER_ACTIONS:
        return ("valid", action_name, follow)
    if len(name_bytes) >= 2 or b"_" in name_bytes or tok == b"~k~":
        return ("unknown", action_name, follow)
    return None


def find_ps2_button_tokens(value):
    """Return all raw PlayStation 2 button tokens present in a GXT byte string."""
    found = []
    pos = 0
    length = len(value)
    while pos < length:
        if value[pos] != 0x7E:
            pos += 1
            continue
        match = _TILDE_TOKEN_RE.match(value, pos)
        if not match:
            break
        tok = match.group(0)
        # Validate action sequences following ~k~ or ~K~ and flag unrecognized action names.
        if tok in (b"~k~", b"~K~"):
            result = _match_action_follow(tok, value, match.end())
            if result is not None:
                kind, _, follow = result
                if kind == "valid":
                    if tok == b"~k~":
                        pos = follow.end()
                        continue
                else:
                    found.append((tok + follow.group(0)).decode("latin1"))
                    pos = follow.end()
                    continue
        if tok in PS2_BUTTON_TOKENS:
            found.append(tok.decode("ascii"))
        pos = match.end()
    return found


def find_action_tokens(value):
    """Return all PC controller action names referenced by ~k~~ACTION~ tokens."""
    actions = []
    pos = 0
    length = len(value)
    while pos < length:
        if value[pos] != 0x7E:
            pos += 1
            continue
        match = _TILDE_TOKEN_RE.match(value, pos)
        if not match:
            break
        tok = match.group(0)
        if tok in (b"~k~", b"~K~"):
            result = _match_action_follow(tok, value, match.end())
            if result is not None:
                _, action_name, follow = result
                actions.append(action_name)
                pos = follow.end()
                continue
        pos = match.end()
    return actions


def remap_ps2_tokens(table_name, key_crc, value):
    """Remap PlayStation 2 button codes in one GXT entry to PC action tokens.

    Returns (new_bytes, list_of_(raw_token, action_name)) while preserving all
    color codes, newlines, ~1~ number placeholders, ~a~ string placeholders,
    and already-converted ~k~~ACTION~ sequences verbatim.
    """
    if b"~" not in value:
        return value, []

    overrides = ENTRY_BUTTON_OVERRIDES.get((table_name, key_crc), {})
    out = bytearray()
    replacements = []
    pos = 0
    length = len(value)
    while pos < length:
        tilde = value.find(b"~", pos)
        if tilde < 0:
            out.extend(value[pos:])
            break
        out.extend(value[pos:tilde])
        match = _TILDE_TOKEN_RE.match(value, tilde)
        if not match:
            out.extend(value[tilde:])
            break
        tok = match.group(0)
        if tok in (b"~k~", b"~K~"):
            result = _match_action_follow(tok, value, match.end())
            if result is not None:
                kind, action_name, follow = result
                if kind == "valid":
                    out.extend(b"~k~")
                    out.extend(follow.group(0))
                    if tok == b"~K~":
                        replacements.append((tok.decode("ascii"), action_name))
                else:
                    # Leave unrecognized action tokens intact so verification flags them.
                    out.extend(tok)
                    out.extend(follow.group(0))
                pos = follow.end()
                continue
        if tok in PS2_BUTTON_TOKENS:
            button_key = _normalize_button(tok)
            action = overrides.get(button_key, DEFAULT_BUTTON_ACTIONS[button_key])
            out.extend(b"~k~~")
            out.extend(action.encode("ascii"))
            out.extend(b"~")
            replacements.append((tok.decode("ascii"), action))
            pos = match.end()
            continue
        out.extend(tok)
        pos = match.end()
    return bytes(out), replacements


def port_texts_for_language(language):
    """Return {key_name: (crc32, encoded_bytes)} for one GXT language name."""
    upper = language.upper()
    try:
        lang_index = LANGUAGES.index(upper)
    except ValueError:
        raise TextError(f"unsupported GXT language {language!r}") from None
    result = {}
    for key_name, translations in PORT_TEXTS.items():
        result[key_name] = (gxt_hash(key_name), encode_gxt_text(translations[lang_index]))
    return result


def convert_gxt(data, language="AMERICAN"):
    """Convert one PlayStation 2 GXT archive to PC action tokens plus port texts.

    Returns (converted_bytes, stats_dict) where stats_dict lists remapped entries,
    injected keys, and any remaining raw PlayStation 2 button codes.
    """
    header, tables = read_gxt(data)
    remapped = []
    leftover = []
    converted_tables = {}

    for table_name, entries in tables.items():
        new_entries = {}
        for key_crc, value in entries.items():
            new_value, replacements = remap_ps2_tokens(table_name, key_crc, value)
            if replacements:
                remapped.append({
                    "table": table_name,
                    "hash": f"{key_crc:08X}",
                    "replacements": replacements,
                    "before": decode_gxt_text(value),
                    "after": decode_gxt_text(new_value),
                })
            remaining = find_ps2_button_tokens(new_value)
            if remaining:
                leftover.append((table_name, f"{key_crc:08X}", remaining))
            new_entries[key_crc] = new_value
        converted_tables[table_name] = new_entries

    injected = []
    preserved_existing = []
    main_table = converted_tables["MAIN"]
    for key_name, (key_crc, encoded) in sorted(port_texts_for_language(language).items()):
        if key_crc in main_table:
            preserved_existing.append(key_name)
        else:
            main_table[key_crc] = encoded
            injected.append(key_name)

    out_bytes = write_gxt(converted_tables, header or GXT_HEADER)
    stats = {
        "language": language.upper(),
        "tables": len(converted_tables),
        "entries": sum(len(entries) for entries in converted_tables.values()),
        "remapped_entries": remapped,
        "remapped_count": len(remapped),
        "token_replacements": sum(len(item["replacements"]) for item in remapped),
        "leftover_ps2_tokens": leftover,
        "injected_keys": injected,
        "injected_count": len(injected),
        "preserved_existing_keys": preserved_existing,
    }
    return out_bytes, stats


def disc_languages(image):
    """Return all supported GXT languages present under TEXT/ on a DiscImage."""
    present = []
    for language in LANGUAGES:
        if f"TEXT/{language}.GXT" in image.files:
            present.append(language)
    return present


def convert_disc_texts(image, output_dir):
    """Convert every GXT language on a DiscImage into output_dir/text/<lang>.gxt."""
    languages = disc_languages(image)
    if not languages:
        raise TextError("disc image has no recognized TEXT/*.GXT files")
    text_dir = Path(output_dir) / "text"
    text_dir.mkdir(parents=True, exist_ok=True)
    results = {}
    for language in languages:
        raw = image.read(f"TEXT/{language}.GXT")
        converted, stats = convert_gxt(raw, language)
        target = text_dir / f"{language.lower()}.gxt"
        target.write_bytes(converted)
        results[language] = stats
    return results


def format_report(disc_label, results):
    """Format a human-readable verification report covering every converted text."""
    lines = [f"Disc: {disc_label}"]
    for language, stats in results.items():
        lines.append(
            f"\n=== {language}.GXT ===\n"
            f"Tables: {stats['tables']}, Entries: {stats['entries']}, "
            f"Remapped entries: {stats['remapped_count']}, "
            f"Token replacements: {stats['token_replacements']}, "
            f"Leftover PS2 tokens: {len(stats['leftover_ps2_tokens'])}, "
            f"Injected keys: {stats['injected_count']}"
        )
        lines.append(f"Injected keys ({stats['injected_count']}): {', '.join(stats['injected_keys'])}")
        for item in stats["remapped_entries"]:
            pairs = ", ".join(f"{src}->{dst}" for src, dst in item["replacements"])
            lines.append(f"  {item['table']}:{item['hash']} [{pairs}] | {item['after']}")
    return "\n".join(lines) + "\n"


def main(arguments=None):
    """CLI entry point to convert all GXT files from a PlayStation 2 ISO."""
    parser = argparse.ArgumentParser(
        description="Convert PlayStation 2 disc GXT text files across all languages on the disc."
    )
    parser.add_argument("--disc", type=Path, required=True, help="PlayStation 2 ISO image (read-only)")
    parser.add_argument("--output", type=Path, required=True, help="output directory for text/*.gxt")
    parser.add_argument("--report", type=Path, help="optional path to write the conversion report")
    options = parser.parse_args(arguments)

    import disc

    try:
        image = disc.DiscImage(options.disc)
        try:
            results = convert_disc_texts(image, options.output)
        finally:
            image.close()

        for language, stats in results.items():
            print(
                f"{language}: {stats['tables']} tables, {stats['entries']} entries, "
                f"{stats['remapped_count']} remapped ({stats['token_replacements']} tokens), "
                f"{len(stats['leftover_ps2_tokens'])} leftover PS2 codes, "
                f"{stats['injected_count']} injected keys"
            )
        if options.report is not None:
            options.report.parent.mkdir(parents=True, exist_ok=True)
            options.report.write_text(format_report(options.disc.name, results), encoding="utf-8")
    except (OSError, disc.DiscError, TextError) as error:
        print(f"texts: {error}", file=sys.stderr)
        return 2
    if any(stats["leftover_ps2_tokens"] for stats in results.values()):
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
