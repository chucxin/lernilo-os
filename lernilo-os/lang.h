// The languages of the OS, and all its texts.
//
// To add a language: a line in LANGS, one more column in every row below, and LANG_N.
// Apps bring their own texts (lang.lua); they see the chosen language as sys.lang().
#pragma once
#include <Arduino.h>

const int LANG_N = 6;
struct Lang { const char *code, *name; };
const Lang LANGS[LANG_N] = {
  {"eo", "Esperanto"}, {"en", "English"}, {"vi", "Tiếng Việt"},
  {"zh-Hans", "简体中文"}, {"zh-Hant", "繁體中文"}, {"ko", "한국어"},
};
const int LANG_DEFAULT = 1;  // English, until one is chosen in the settings
int uiLang = LANG_DEFAULT;   // index in LANGS

int langIndex(const String& code) {
  for (int i = 0; i < LANG_N; i++) if (code == LANGS[i].code) return i;
  return -1;
}

//    name           Esperanto, English, Vietnamese, Simplified Chinese, Traditional Chinese, Korean
#define TEXTS(X) \
  X(SETTINGS,      "Agordoj", "Settings", "Cài đặt", "设置", "設定", "설정") \
  X(LANGUAGE,      "Lingvo", "Language", "Ngôn ngữ", "语言", "語言", "언어") \
  X(CANCEL,        "Nuligi", "Cancel", "Hủy", "取消", "取消", "취소") \
  X(CLOSE,         "Fermi", "Close", "Đóng", "关闭", "關閉", "닫기") \
  X(OK,            "Bone", "OK", "OK", "确定", "確定", "확인") \
  X(YES,           "jes", "yes", "có", "是", "是", "예") \
  X(NO,            "ne", "no", "không", "否", "否", "아니요") \
  X(KEY_SPACE,     "spaco", "space", "cách", "空格", "空格", "띄어쓰기") \
  X(KEY_DELETE,    "forigi", "delete", "xóa", "删除", "刪除", "지우기") \
  /* settings */ \
  X(SLEEP_AFTER,   "Dormi post", "Sleep after", "Ngủ sau", "自动休眠", "自動休眠", "자동 잠자기") \
  X(MINUTES,       "min", "min", "ph", "分", "分", "분") \
  X(NEVER,         "neniam", "never", "không", "从不", "永不", "안 함") \
  X(USB_AWAKE,     "Resti veka per USB-kurento", "Stay awake on USB power", "Luôn bật khi cắm USB", "接通 USB 电源时不休眠", "接上 USB 電源時不休眠", "USB 전원 사용 중 켜 두기") \
  X(SLEEP_SCREEN,  "Ekrano dum dormo", "Sleep screen", "Màn hình khi ngủ", "休眠画面", "休眠畫面", "잠자기 화면") \
  X(PLAIN,         "simpla", "simple", "đơn giản", "简洁", "簡潔", "단순") \
  X(UPDATE_KEY,    "Ŝlosilo por ĝisdatigoj kaj apoj", "Key for updates and apps", "Mã để cập nhật và cài ứng dụng", "更新和安装应用的密钥", "更新和安裝應用程式的金鑰", "업데이트 및 앱 설치 키") \
  X(WEB_PAGE,      "Apoj, horzono kaj dosieroj:", "Apps, time zone and files:", "Ứng dụng, múi giờ và tệp:", "应用、时区和文件：", "應用程式、時區和檔案：", "앱, 시간대, 파일:") \
  X(NOT_ONLINE,    "(ne konektita al WiFi)", "(not connected to WiFi)", "(chưa kết nối WiFi)", "（未连接 WiFi）", "（未連線 WiFi）", "(WiFi에 연결되지 않음)") \
  /* power and sleep */ \
  X(SLIDE_OFF,     "glitu por malŝalti", "slide to power off", "trượt để tắt máy", "滑动来关机", "滑動來關機", "밀어서 전원 끄기") \
  X(SLIDE_SLEEP,   "glitu por dormi", "slide to sleep", "trượt để ngủ", "滑动来休眠", "滑動來休眠", "밀어서 잠자기") \
  X(SLIDE_RESTART, "glitu por restartigi", "slide to restart", "trượt để khởi động lại", "滑动来重新启动", "滑動來重新啟動", "밀어서 다시 시작") \
  X(NOTE_USB,      "Per USB ĝi ne malŝaltiĝas, nur dormas.", "On USB power it only sleeps.", "Khi cắm USB, máy chỉ ngủ, không tắt.", "接通 USB 电源时只会休眠，不会关机。", "接上 USB 電源時只會休眠，不會關機。", "USB 전원 사용 중에는 잠자기만 됩니다.") \
  X(NOTE_OFF,      "Malŝaltita: premu la butonon por ŝalti.", "When off: press the button to turn on.", "Khi tắt: nhấn nút để bật.", "关机后：按按钮开机。", "關機後：按按鈕開機。", "꺼졌을 때: 버튼을 눌러 켜세요.") \
  X(NOTE_SLEEP,    "Dormanta: tuŝu la ekranon por veki.", "When asleep: touch the screen to wake.", "Khi ngủ: chạm màn hình để đánh thức.", "休眠时：触摸屏幕唤醒。", "休眠時：觸碰螢幕喚醒。", "잠자는 중: 화면을 터치해 깨우세요.") \
  X(PRESS_TO_ON,   "Premu la butonon por ŝalti", "Press the button to turn on", "Nhấn nút để bật", "按按钮开机", "按按鈕開機", "버튼을 눌러 켜기") \
  X(TOUCH_TO_WAKE, "Tuŝu la ekranon por veki", "Touch the screen to wake", "Chạm màn hình để đánh thức", "触摸屏幕唤醒", "觸碰螢幕喚醒", "화면을 터치해 깨우기") \
  X(TOUCH_TO_GO_ON,"Tuŝu la ekranon por daŭrigi", "Touch the screen to continue", "Chạm màn hình để tiếp tục", "触摸屏幕继续", "觸碰螢幕繼續", "화면을 터치해 계속하기") \
  X(RESTARTING,    "Restartigante...", "Restarting...", "Đang khởi động lại...", "正在重新启动...", "正在重新啟動...", "다시 시작하는 중...") \
  X(UPDATING,      "Ĝisdatigante...", "Updating...", "Đang cập nhật...", "正在更新...", "正在更新...", "업데이트 중...") \
  /* WiFi */ \
  X(WIFI_LIST,     "WiFi-retoj", "WiFi", "Mạng WiFi", "WiFi 网络", "WiFi 網路", "WiFi 목록") \
  X(RESCAN,        "Reskani", "Scan", "Quét lại", "重新扫描", "重新掃描", "다시 검색") \
  X(CONNECTED,     "konektita", "connected", "đã kết nối", "已连接", "已連線", "연결됨") \
  X(SCANNING,      "Skanante...", "Scanning...", "Đang quét...", "正在扫描...", "正在掃描...", "검색 중...") \
  X(NO_NETWORK,    "Neniu reto trovita", "No networks found", "Không tìm thấy mạng nào", "未找到网络", "找不到網路", "네트워크를 찾을 수 없음") \
  X(PASSWORD_FOR,  "Pasvorto por", "Password for", "Mật khẩu của", "输入密码", "輸入密碼", "비밀번호 입력") \
  X(CONNECT,       "Konekti", "Connect", "Kết nối", "连接", "連線", "연결") \
  X(CONNECTING,    "Konektante...", "Connecting...", "Đang kết nối...", "正在连接...", "正在連線...", "연결 중...") \
  X(CONNECT_FAIL,  "Malsukcesis konekti", "Could not connect", "Không kết nối được", "连接失败", "連線失敗", "연결하지 못했습니다") \
  X(CHECK_PASSWORD,"Malsukcesis. Kontrolu la pasvorton.", "Failed. Check the password.", "Không được. Hãy kiểm tra mật khẩu.", "连接失败，请检查密码。", "連線失敗，請檢查密碼。", "실패했습니다. 비밀번호를 확인하세요.") \
  /* apps */ \
  X(APP_STOPPED,   "%s ĉesis", "%s stopped", "%s đã dừng", "%s 已停止", "%s 已停止", "%s 중지됨") \
  X(HOME,          "Hejmen", "Home", "Trang chủ", "主屏幕", "主畫面", "홈") \
  X(RETRY,         "Reprovi", "Try again", "Thử lại", "重试", "重試", "다시 시도") \
  X(NO_APPS,       "Ankoraŭ neniu apo", "No apps yet", "Chưa có ứng dụng", "还没有应用", "還沒有應用程式", "아직 앱이 없음") \
  X(NO_SD,         "Neniu SD-karto", "No SD card", "Không có thẻ SD", "没有 SD 卡", "沒有 SD 卡", "SD 카드 없음") \
  X(INSTALL_WEB,   "Instalu apojn per la retpaĝo:", "Install apps on this web page:", "Cài ứng dụng qua trang web:", "通过网页安装应用：", "透過網頁安裝應用程式：", "웹페이지에서 앱을 설치하세요:") \
  X(INSERT_SD,     "Enmetu SD-karton kaj restartigu", "Insert an SD card and restart", "Lắp thẻ SD rồi khởi động lại", "请插入 SD 卡并重新启动", "請插入 SD 卡並重新啟動", "SD 카드를 넣고 다시 시작하세요") \
  /* answers to web requests, and errors */ \
  X(ERROR,         "Eraro: ", "Error: ", "Lỗi: ", "错误：", "錯誤：", "오류: ") \
  X(NOT_FOUND,     "Ne trovita", "Not found", "Không tìm thấy", "未找到", "找不到", "찾을 수 없음") \
  X(WRONG_KEY,     "Malĝusta ŝlosilo.", "Wrong key.", "Sai mã.", "密钥错误。", "金鑰錯誤。", "키가 틀렸습니다.") \
  X(MANY_KEYS,     "Tro da malĝustaj ŝlosiloj. Atendu minuton.", "Too many wrong keys. Wait a minute.", "Sai mã quá nhiều lần. Hãy đợi một phút.", "密钥错误次数过多，请等待一分钟。", "金鑰錯誤次數過多，請等待一分鐘。", "키를 너무 많이 틀렸습니다. 1분 기다리세요.") \
  X(BAD_TZ,        "Nevalida horzono.", "Invalid time zone.", "Múi giờ không hợp lệ.", "时区无效。", "時區無效。", "잘못된 시간대입니다.") \
  X(NO_SD_IN,      "Neniu SD-karto en la aparato.", "No SD card in the device.", "Không có thẻ SD trong máy.", "设备中没有 SD 卡。", "裝置中沒有 SD 卡。", "기기에 SD 카드가 없습니다.") \
  X(SD_WRITE,      "Ne eblis skribi al la SD-karto.", "Could not write to the SD card.", "Không ghi được vào thẻ SD.", "无法写入 SD 卡。", "無法寫入 SD 卡。", "SD 카드에 쓸 수 없습니다.") \
  X(SD_FULL,       "La SD-karto estas plena aŭ difektita.", "The SD card is full or damaged.", "Thẻ SD đã đầy hoặc bị hỏng.", "SD 卡已满或已损坏。", "SD 卡已滿或已損壞。", "SD 카드가 가득 찼거나 손상되었습니다.") \
  X(SD_READ,       "Eraro dum legado de la SD-karto", "Error reading the SD card", "Lỗi khi đọc thẻ SD", "读取 SD 卡出错", "讀取 SD 卡時發生錯誤", "SD 카드 읽기 오류") \
  X(NO_FILE,       "Neniu dosiero.", "No file.", "Không có tệp.", "没有文件。", "沒有檔案。", "파일이 없습니다.") \
  X(FILE_BIG,      "La dosiero estas tro granda.", "The file is too large.", "Tệp quá lớn.", "文件太大。", "檔案太大。", "파일이 너무 큽니다.") \
  X(FILE_SAVE,     "Ne eblis konservi la dosieron.", "Could not save the file.", "Không lưu được tệp.", "无法保存文件。", "無法儲存檔案。", "파일을 저장할 수 없습니다.") \
  X(FILE_OPEN,     "Ne eblis malfermi la dosieron", "Could not open the file", "Không mở được tệp", "无法打开文件", "無法開啟檔案", "파일을 열 수 없습니다") \
  X(FILE_MISSING,  "Mankas dosiero: ", "Missing file: ", "Thiếu tệp: ", "缺少文件：", "缺少檔案：", "없는 파일: ") \
  X(NO_MEMORY,     "Ne sufiĉas memoro", "Not enough memory", "Không đủ bộ nhớ", "内存不足", "記憶體不足", "메모리가 부족합니다") \
  X(BAD_NAME,      "Nevalida nomo de apo aŭ dosiero.", "Invalid app or file name.", "Tên ứng dụng hoặc tệp không hợp lệ.", "应用或文件名无效。", "應用程式或檔案名稱無效。", "앱 또는 파일 이름이 잘못되었습니다.") \
  X(NEED_MAIN,     "La listo devas enhavi main.lua.", "The list must include main.lua.", "Danh sách phải có main.lua.", "列表中必须有 main.lua。", "清單中必須有 main.lua。", "목록에 main.lua가 있어야 합니다.") \
  X(APP_UNKNOWN,   "La apo ne troviĝis.", "App not found.", "Không tìm thấy ứng dụng.", "未找到该应用。", "找不到該應用程式。", "앱을 찾을 수 없습니다.") \
  X(APP_ERROR,     "Eraro en la apo: ", "Error in the app: ", "Lỗi trong ứng dụng: ", "应用出错：", "應用程式發生錯誤：", "앱 오류: ")

enum TextId {
#define X(id, ...) T_##id,
  TEXTS(X)
#undef X
};
const char* const TEXT[][LANG_N] = {
#define X(id, ...) {__VA_ARGS__},
  TEXTS(X)
#undef X
};
const char* tr(TextId id) { return TEXT[id][uiLang]; }
