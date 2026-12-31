"""Korean PC labels and open-font cells for the patch's syllables.

Only open fonts are used here. No disc, glyph bitmaps or story text are inputs.
"""

from functools import lru_cache

from PIL import Image, ImageDraw, ImageFont

from hangul_codec import HANGUL

COMMANDS = (
    "이어서 하기", "모험의 서 고르기", "모험의 서 만들기", "모험의 서 관리",
    "게임 설정", "게임 끝내기", "불러오는 중…", "저장하는 중…", "모험의 서 지우기",
    "빈자리가 없습니다", "백업에 실패했습니다. 지우지 않았습니다.", "주인공의 이름",
    "저장할 곳 고르기", "모험의 서를 확인하는 중…", "모험의 서가 없습니다",
    "저장 데이터를 읽을 수 없습니다", "지우는 중…", "저장했습니다",
    "모험의 서를 지웠습니다", "모험의 서 ", "0123456789",
    "어느 모험의 서로 모험하시겠습니까?", "어느 모험의 서를 지우시겠습니까?",
)

SETTINGS = {
    "itemIcons": "DS 아이템 아이콘",
    "battlePortraits": "전투 초상화",
    "portraitFrame": "얼굴 테두리",
    "textures": "HD 텍스처",
    "texturesHint": "mods/textures 폴더에 텍스처 팩을 넣고 다시 시작하세요.",
    "video": "화면 설정",
    "system": "언어와 조작",
    "aid": "모험 지원",
    "defaults": "새 모험 설정",
    "home": "메인 메뉴로",
    "resume": "모험 계속하기",
    "save": "빠른 저장",
    "load": "빠른 불러오기",
    "title": "타이틀로 돌아가기",
    "quit": "게임 끝내기",
    "look": "화면 필터",
    "crt": "브라운관",
    "scale": "렌더링 배율",
    "sharp": "글자와 메뉴",
    "crop": "화면 가장자리 자르기",
    "aspect": "화면 비율",
    "layout": "메뉴 배치",
    "full": "전체 화면",
    "lang": "언어",
    "keys": "키 확인",
    "edit": "키 변경",
    "exp": "경험치",
    "gold": "골드",
    "speed": "게임 속도",
    "sound": "음성",
    "music": "음악 음량",
    "fx": "효과음 음량",
    "text": "글자 속도",
    "on": "켜기",
    "off": "끄기",
    "wide": "와이드",
    "compat": "원래 배치",
    "native": "1x(원본)",
    "custom": "사용자 지정",
    "missing": "사용할 수 없음",
    "stereo": "스테레오",
    "mono": "모노",
    "soft": "부드럽게",
    "clear": "또렷하게",
    "max": "가장 또렷하게",
    "crisp": "선명하게",
    "crispAA": "선명하게 + 보정",
    "softAA": "부드럽게 + 보정",
    "sharpAA": "또렷하게 + 보정",
    "choose": "어떤 설정을 바꾸시겠습니까?",
    "adjust": "좌우로 변경, 취소로 돌아가기",
    "newHint": "새로운 모험에만 적용됩니다. 글자 속도는 1이 가장 빠릅니다.",
    "boostHint": "이 설정은 다음 모험에도 이어집니다.",
    "again": "저장하지 않은 진행은 사라집니다. 정말 하시겠습니까?",
    "restart": "다음에 게임을 시작할 때 적용됩니다.",
    "locked": "런처에서 변경해 주세요.",
    "languageHint": "결정하면 다음 실행부터 바뀝니다. 저장은 언어별로 나뉩니다.",
    "install": "설치되지 않았습니다. 런처에서 디스크를 추가해 주세요.",
    "importDisc": "결정하면 다음 실행 때 디스크를 추가합니다.",
    "importNext": "다음에 시작할 때 디스크를 추가합니다.",
    "failed": "설정을 저장하지 못했습니다.",
    "back": "돌아가기",
    "restore": "기본 설정으로 되돌리기",
    "confirmReset": "기본 키 설정으로 되돌릴까요? 한 번 더 결정해 주세요.",
    "capture": "키나 마우스 버튼을 눌러 주세요. Esc로 취소합니다.",
    "bindings": "위아래로 스크롤, 취소로 돌아가기",
    "bind": "변경할 동작을 골라 주세요.",
    "unbound": "지정 안 됨",
    "help": "결정으로 선택, 취소로 돌아가기",
    "up": "방향키 위",
    "down": "방향키 아래",
    "left": "방향키 왼쪽",
    "right": "방향키 오른쪽",
    "lu": "왼쪽 스틱 위",
    "ld": "왼쪽 스틱 아래",
    "ll": "왼쪽 스틱 왼쪽",
    "lr": "왼쪽 스틱 오른쪽",
    "ru": "오른쪽 스틱 위",
    "rd": "오른쪽 스틱 아래",
    "rl": "오른쪽 스틱 왼쪽",
    "rr": "오른쪽 스틱 오른쪽",
    "cross": "엑스",
    "circle": "동그라미",
    "square": "네모",
    "triangle": "세모",
    "roll": "구르기",
    "rage": "L3 + R3",
    "cn": "중국어",
    "en": "영어",
    "jp": "일본어",
    "ar": "아랍어",
    "encounters": "적 출현율",
    "drops": "아이템 획득률",
    "recruits": "동료가 될 확률",
    "confirmButton": "결정 버튼",
    "changeButton": "결정 버튼 변경",
    "choosePrompt": "결정에 사용할 버튼을 눌러 주세요.",
    "padOK": "결정",
    "padBack": "취소",
    "useButton": "한 번 더 누르면 결정",
    "retryButton": "다시 고르기",
    "padExit": "돌아가기",
    "savingFailed": "저장하지 못했습니다. 다시 시도하거나 돌아가 주세요.",
    "diary": "대화 기록",
    "autoSave": "자동 저장",
    "dialogRate": "대화 속도",
    "emptySlot": "비어 있음",
    "replaceSlot": "이 기록에 덮어쓰시겠습니까?",
    "readSlot": "이 기록을 불러올까요? 저장하지 않은 진행은 사라집니다.",
    "pickSlot": "저장할 자리를 골라 주세요.",
    "pickLoad": "이어서 할 기록을 골라 주세요.",
    "noPages": "아직 대화 기록이 없습니다.",
    "flip": "좌우로 페이지를 넘깁니다.",
    "site": "장소",
    "whenSaved": "저장 시각",
    "worldArea": "세계 지도",
    "castleArea": "성",
    "townArea": "마을",
    "dungeonArea": "던전",
    "shipArea": "배",
    "battleArea": "전투",
    "instantText": "즉시",
    "autoHint": "이동과 전투 뒤에 세 기록을 차례로 갱신합니다.",
    "textHint": "R2나 왼쪽 Ctrl을 누르고 있으면 대화가 바로 나옵니다.",
    "snapshots": "빠른 저장",
    "autoSlot": "자동",
    "manualSlot": "기록",
    "saveReady": "모험을 기록했습니다.",
    "loadReady": "모험을 다시 시작합니다.",
    "mapArea": "필드",
    "screenMode": "화면 모드",
    "frameRate": "프레임 속도",
    "cardCheck": "카드가 바뀌었거나 확인할 수 없습니다. 6초 안에 다시 고르면 지금 카드로 계속합니다.",
    "slotError": "이 기록을 저장하거나 불러올 수 없습니다.",
    "storyClassic": "클래식",
    "storyExtra": "리마스터",
    "storyOriginal": "PS2판 이야기를 그대로 즐깁니다.",
    "storyAdded": "DS판의 동료 대화와 추가 이벤트가 포함됩니다.",
    "storyFixed": "이 모험의 서에서는 나중에 바꿀 수 없습니다.",
    "needDS": "이 기록을 사용하려면 DS판을 다시 가져와 주세요.",
    "keepLog": "모험의 기록은 안전합니다.",
    "backTitle": "결정을 누르면 타이틀로 돌아갑니다.",
    "chatPortraits": "동료 대화 얼굴 표시",
    "saveDamaged": "열 수 없는 빠른 저장이 있습니다.",
    "savePreserved": "원래 파일은 그대로 남아 있습니다.",
    "saveRecover": "이전 버전이나 백업으로 시도해 주세요.",
    "saveClash": "두 버전이 같은 자리를 사용했습니다.",
    "saveChosen": "자리마다 가장 새로운 기록을 표시합니다.",
    "saveStorage": "복사하지 못한 빠른 저장이 있습니다.",
    "saveRetry": "남은 용량과 권한을 확인하고 다시 시작해 주세요.",
    "saveAccept": "결정을 누르면 계속합니다.",
    "noPhoto": "미리 보기 없음",
    "unreadable": "읽을 수 없음",
    "cardMismatch": "카드가 바뀌었거나 확인할 수 없습니다.",
    "cardResume": "지금 카드로 계속하려면 F8을 두 번 눌러 주세요.",
    "exitFailed": "저장하지 못해 게임을 끝내지 않았습니다.",
    "exitRetry": "남은 용량을 확인하고 다시 시도해 주세요.",
    "exitSkip": "저장하지 않고 끝내려면 자동 저장을 꺼 주세요.",
    "sessionSlot": "지난번에 이어서",
    "fontStyle": "글꼴",
    "manageLogs": "모험의 서 관리",
    "eraseBook": "모험의 서 지우기",
    "fullCopy": "진행 상황 백업",
    "sendCopy": "Transfers로 내보내기",
    "readCopy": "별도 기록으로 복원",
    "bringCopy": "별도 기록으로 가져오기",
    "switchCopy": "기록 전환",
    "modelPick": "캐릭터 모델",
    "resourcePick": "리소스 모드",
    "accessPick": "읽기 편하게",
    "largeType": "메뉴 글자 크게",
    "contrastType": "창을 더 어둡게",
    "steadyType": "메뉴 깜박임 줄이기",
    "confirmCopy": "적용하고 타이틀 화면으로 돌아갈까요?",
    "copyHint": "지금 진행 상황은 그대로 남습니다.",
    "copyDone": "완료했습니다",
    "copyFail": "적용하지 못했습니다. 파일과 남은 용량을 확인해 주세요.",
    "copyNone": "맞는 기록이 없습니다",
    "copyWrong": "디스크와 DS 데이터, 모드를 확인해 주세요.",
    "modBroken": "잘못된 모드입니다. 원래 그래픽을 사용합니다.",
    "mainCopy": "원래 기록",
    "copyReturn": "돌아가기",
    "copyOff": "끄기",
    "copyOn": "켜기",
    "chooseFriend": "누구와 이야기할까요?",
    "inWagon": "마차",
    "inFront": "파티",
    "noReply": "할 말 없음",
    "unwell": "쓰러짐",
    "unreachable": "마차가 못 들어옴",
    "aloneNow": "이야기할 동료가 없습니다.",
    "travelBook": "여행 기록",
    "creatures": "몬스터 도감",
    "alliesMet": "동료가 됨",
    "regionsMet": "가 본 곳",
    "boxesFound": "연 보물 상자",
    "sightings": "만남",
    "noneSeen": "아직 기록이 없습니다.",
    "attackPower": "공격력",
    "guardPower": "수비력",
    "agilityStat": "민첩성",
    "lootOdds": "아이템 확률",
    "joinOdds": "동료 확률",
    "logNotice": "확인된 기록만 표시합니다. 예전 방문은 빠져 있을 수 있습니다.",
    "logHint": "좌우: 페이지 넘기기    결정: 골라 보기",
    "baseOdds": "기본 확률",
    "boxesLeft": "열지 않음",
    "boxesSpecial": "조건 있음",
    "trapsFound": "찾은 함정",
    "logUnavailable": "기록을 읽을 수 없습니다.",
    "mapList": "발견한 장소",
    "chestList": "보물 상자",
    "revealedMap": "탐험한 지역",
    "myPlaces": "지도 표시",
    "onMap": "지도에 표시된 곳",
    "storedHere": "함께하는 동료",
    "baseInfo": "기본 아이템 확률과 첫 동료 확률",
    "es": "스페인어",
    "speakerBox": "이름 창",
    "translation": "이야기 글",
    "discText": "디스크 원문",
    "dsEnglish": "DS 영어",
    "dsImport": "북미판 DS 게임을 가져오면 DS 영어를 쓸 수 있습니다.",
    "dsDisc": "DS 영어는 일본어판이나 영어판 디스크가 필요합니다.",
    "invertX": "오른쪽 스틱 좌우 반전",
    "quickAction": "빠른 행동",
    "actionHint": "이동 중 결정 버튼으로 행동하고 세모 버튼으로 메뉴를 엽니다.",
    "fontSize": "글자 크기",
    "ko": "한국어",
}

# Short commands inside the game window. These use the compact cells of the
# disc, so every syllable must exist in the patch's own character table.
FIELD = {
    "itemIcons": "DS 아이콘",
    "battlePortraits": "전투 얼굴",
    "portraitFrame": "얼굴 테두리",
    "textures": "고화질 질감",
    "settings": "설정", "picture": "화면 설정", "boosts": "모험 지원", "language": "언어",
    "keys": "버튼 설정", "save": "빠른 저장", "load": "빠른 불러오기", "home": "타이틀로",
    "quit": "게임 끝내기", "filter": "화질", "scale": "배율", "sharp": "글자",
    "crop": "가장자리", "aspect": "화면비", "layout": "메뉴", "full": "전체화면",
    "exp": "경험치", "gold": "골드", "speed": "속도", "on": "켜기", "off": "끄기",
    "normal": "보통", "soft": "부드럽게", "clear": "선명하게", "strong": "더 선명하게",
    "wide": "와이드", "back": "돌아가기", "next": "다음 쪽", "reset": "원래대로",
    "press": "키 입력", "start": "다음", "locked": "런처", "missing": "사용 불가",
    "add": "추가", "jp": "일본어", "cn": "중국어", "en": "영어", "confirm": "괜찮습니까",
    "pad0": "십자 위", "pad1": "십자 아래", "pad2": "십자 왼쪽", "pad3": "십자 오른쪽",
    "pad4": "Ｌ 위", "pad5": "Ｌ 아래", "pad6": "Ｌ 왼쪽", "pad7": "Ｌ 오른쪽",
    "pad8": "Ｒ 위", "pad9": "Ｒ 아래", "pad10": "Ｒ 왼쪽", "pad11": "Ｒ 오른쪽",
    "pad12": "엑스", "pad13": "동그라미", "pad14": "네모", "pad15": "세모",
    "apply": "적용", "ar": "아랍어", "encounters": "적 출현", "drops": "전리품",
    "recruits": "동료", "confirmButton": "결정 버튼", "screenMode": "모드",
    "frameRate": "프레임", "diary": "대화 기록", "slots": "빠른 저장", "autoSave": "자동 저장",
    "dialogRate": "대화 속도", "instant": "즉시", "chatPortraits": "대화 얼굴",
    "fontStyle": "글꼴", "logbook": "여행 기록", "es": "스페인어", "speakerBox": "이름 창",
    "fontSize": "글자 크기", "ko": "한국어",
    "storyText": "다음 글", "discText": "디스크", "dsEnglish": "DS 영어",
    "needDisc": "일영판 전용", "needUS": "북미 DS 필요", "invertX": "좌우 반전", "quickAction": "빠른 행동",
}


def encode(text):
    """Return a field label in the patch's encoding."""
    cells = {char: code for code, char in HANGUL.items()}
    return b"".join(cells[c].to_bytes(2, "big") if c in cells else
                    (c if c != " " else "\u3000").encode("cp932") for c in text)


@lru_cache(None)
def face():
    return ImageFont.truetype("NotoSansCJK-Regular.ttc", 280)


# The game keeps each syllable at the left of its sprite. Dialogue letters
# take 17 of the 19 units they advance, in a sprite of 21.0625 by 23. The
# rest separates them from the corner after a speaker name. Menu letters
# fill a sprite of 15 by 19.9375. Fit the face's own advance to those widths.
CELLS = {20: (21.0625, 23.0, 17.25, 21.5), 21: (15.0, 19.9375, 15.0, 17.5)}

# These symbols sit at the left of their cells too, unlike the Japanese font.
# Fit them to the ink on the disc, using faces with similar proportions.
FITTED = {0x8141: ("\u3001", "NotoSansCJK"), 0x8145: ("\u30fb", "NotoSansCJK"),
          0x815B: ("\u30fc", "NotoSansCJK"), 0x8175: ("\u300c", "NotoSansCJK"),
          0x8269: ("J", "NotoSansCJK"), 0x8270: ("Q", "NotoSansCJK"), 0x828A: ("j", "NotoSansMono"),
          **{0x824F + i: (str(i), "NotoSans") for i in range(10)}}


def syllable(char, group):
    font = face()
    width, height, step, em = CELLS[group]
    advance = font.getlength(char)
    canvas = Image.new("L", (round(advance * width / step), round(font.size * height / em)))
    top, bottom = font.getbbox("\uad6d", anchor="ls")[1::2]
    ImageDraw.Draw(canvas).text((0, (canvas.height - top - bottom) / 2), char,
                                font=font, anchor="ls", fill=255)
    return canvas.resize((128, 128), Image.Resampling.LANCZOS)


def fitted(char, family):
    font = ImageFont.truetype(family + "-Regular" + (".ttc" if "CJK" in family else ".ttf"), 280)
    canvas = Image.new("L", (540, 540))
    ImageDraw.Draw(canvas).text((10, 10), char, font=font, anchor="lt", fill=255)
    return canvas.crop(canvas.getbbox()).resize((128, 128), Image.Resampling.LANCZOS)


def game_cells():
    """Yield key, mask, flag and text. Flag 2 marks a mask with its own bearings."""
    for code, char in HANGUL.items():
        for group in CELLS:
            yield (group << 16) | code, syllable(char, group), 2, char
    for code, (char, family) in FITTED.items():
        ink = fitted(char, family)
        for group in CELLS:
            yield (group << 16) | code, ink, 0, char
