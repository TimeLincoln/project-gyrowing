"""Which feature a class, state or string belongs to, by its name."""
import re

# First match wins.
RULES = [
    ("second screen", r"DrcCockpit|DirectEye|ArwingDrc|DrcTvSync|::StateID_DirectDisp"),
    ("aiming and lock-on", r"ShotCursor|LockOn|LockonMgr|Reticle|Sight|Attention(?!_Camera)|_Attention$"),
    ("input", r"InputMgr|VibrationMgr"),
    ("camera", r"Camera"),
    ("player weapons", r"PlayerWeapon|BulletPlayer"),
    ("vehicle: arwing", r"Player(Dummy)?(Arwing|Lwing)"),
    ("vehicle: walker", r"PlayerWalker"),
    ("vehicle: landmaster", r"PlayerLandmaster"),
    ("vehicle: gyrowing and robot", r"Player(Dummy)?Heli"),
    ("vehicle: other", r"PlayerBuggy|PlayerTransform"),
    ("player, common", r"^Player"),
    ("allies", r"^Npc|GeneralPepper"),
    ("bosses", r"Boss|BulletBoss"),
    ("enemies", r"^Enemy|^em[0-9a-f]{4}|^Bullet"),
    ("tutorial and training", r"Tutorial|Training|ExplainOperation"),
    ("HUD", r"Hud|HUD"),
    ("menus and front end", r"^Ui|Menu|Title|Select|Result|ScoreList|Briefing|Pause|Gallery|Arcade"),
    ("missions and flow", r"Phase|Mission|Demo|Event|Scene|AreaTag"),
    ("items", r"^Item"),
    ("stage objects", r"^MapObj|^bm|^db|^ba|^Ba|^bh|Rock|Rubble|Ground|Ships"),
    ("effects and models", r"Effect|Model"),
]


def feature(name):
    for label, pattern in RULES:
        if re.search(pattern, name):
            return label
    return None


# Strings specific enough to place the function that uses them.
STRINGS = [
    ("camera", r"Camera(Param|List|No\d|Offset|Rot)|_Camera_|FreeCamera|CameraSwitch"),
    ("HUD", r"^HUD_"),
    ("input", r"GyroReset"),
    ("tutorial and training", r"^TITLE_TRAINING"),
]

# Library calls that place a function in a system, whatever its class.
IMPORTS = [
    ("input", r"^(vpad|padscore)\."),
    ("second screen", r"^gx2\.GX2\w*DRC"),
    ("audio", r"^snd_"),
    ("save data", r"^nn_save\."),
    ("graphics", r"^gx2\."),
]
