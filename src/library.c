// The ready functions of text, numbers, lists, maps and time, and the groups such as math and random.
// To add one: write a line here, the C function in runtime/library.h (or library_std.h), and when it can
// run in the browser, the same function in runtime/library.js (NULL: it cannot run there yet).
// tests/library/same.an and same.mjs compare the two.
#include "library.h"
#include <string.h>

static const LibFn library[] = {
  // on, name, inputs, result, C, JavaScript, flags, needs
  {"string", "trimStart", "()", "string", "an_trim_start", "trimStart", 0, 0},
  {"string", "trimEnd", "()", "string", "an_trim_end", "trimEnd", 0, 0},
  {"string", "capitalize", "()", "string", "an_capitalize", "capitalize", 0, 0},
  {"string", "indexOf", "(part: string, from: int = 0)", "int?", "an_text_index", "textIndex", 0, 0},
  {"string", "slice", "(start: int, end: int? = null)", "string", "an_text_slice", "textSlice", 0, 0},
  {"string", "padStart", "(length: int, fill: string = \" \")", "string", "an_pad_start", "padStart", L_LINE, 0},
  {"string", "padEnd", "(length: int, fill: string = \" \")", "string", "an_pad_end", "padEnd", L_LINE, 0},
  {"string", "repeat", "(times: int)", "string", "an_repeat", "repeat", L_LINE, 0},
  {"string", "lines", "()", "[string]", "an_lines", "lines", L_TYPE, 0},
  {"string", "slug", "()", "string", "an_slug", "slug", 0, 0},
  {"string", "toInt", "()", "int?", "an_to_int", "toInt", 0, 0},
  {"string", "toFloat", "()", "float?", "an_to_float", "toFloat", 0, 0},
  {"string", "toDecimal", "()", "decimal?", "an_to_dec", "toDecimal", 0, 0},
  {"string", "toTime", "()", "time?", "an_to_time", NULL, L_STD, 0},
  {"string", "isEmpty", "()", "bool", "an_text_is_empty", "isEmpty", 0, 0},
  {"string", "isNumber", "()", "bool", "an_is_number", "isNumber", 0, 0},
  {"string", "first", "()", "string", "an_first_letter", "firstLetter", 0, 0},
  {"string", "last", "()", "string", "an_last_letter", "lastLetter", 0, 0},
  {"string", "words", "()", "[string]", "an_text_words", "words", L_TYPE, 0},
  {"string", "matches", "(pattern: string)", "bool", "an_matches", NULL, L_LINE, 0},
  {"string", "findAll", "(pattern: string)", "[string]", "an_find_all", NULL, L_TYPE | L_LINE, 0},
  {"string", "replacePattern", "(pattern: string, new: string)", "string", "an_replace_pattern", NULL, L_LINE, 0},
  {"string", "isEmail", "()", "bool", "an_is_email", "isEmail", 0, 0},
  {"string", "isUrl", "()", "bool", "an_is_url", "isUrl", 0, 0},
  {"string", "toBytes", "()", "bytes", "an_text_to_bytes", NULL, 0, 0},

  {"bytes", "toText", "()", "string", "an_bytes_to_text", NULL, L_FAILS | L_LINE, 0},
  {"bytes", "toBase64", "()", "string", "an_base64_encode", NULL, 0, 0},
  {"bytes", "toHex", "()", "string", "an_bytes_hex", NULL, 0, 0},
  {"bytes", "toList", "()", "[int]", "an_bytes_list", NULL, L_TYPE, 0},
  {"bytes", "isEmpty", "()", "bool", "an_text_is_empty", NULL, 0, 0},
  {"bytes", "slice", "(start: int, end: int? = null)", "bytes", "an_bytes_slice", NULL, 0, 0},
  {"bytes", "indexOf", "(part: bytes, from: int = 0)", "int?", "an_bytes_index", NULL, 0, 0},
  {"bytes", "startsWith", "(part: bytes)", "bool", "an_bytes_start", NULL, 0, 0},
  {"bytes", "addBytes", "(part: bytes)", NULL, "an_bytes_add", NULL, L_CHANGES, 0},
  {"bytes", "addText", "(text: string)", NULL, "an_bytes_add", NULL, L_CHANGES, 0},
  {"bytes", "readInt8", "(position: int)", "int", "an_bytes_read1_int8", NULL, L_LINE, 0},
  {"bytes", "readUint8", "(position: int)", "int", "an_bytes_read1_uint8", NULL, L_LINE, 0},
  {"bytes", "readInt16", "(position: int, big: bool = false)", "int", "an_bytes_read_int16", NULL, L_LINE, 0},
  {"bytes", "readUint16", "(position: int, big: bool = false)", "int", "an_bytes_read_uint16", NULL, L_LINE, 0},
  {"bytes", "readInt32", "(position: int, big: bool = false)", "int", "an_bytes_read_int32", NULL, L_LINE, 0},
  {"bytes", "readUint32", "(position: int, big: bool = false)", "int", "an_bytes_read_uint32", NULL, L_LINE, 0},
  {"bytes", "readInt64", "(position: int, big: bool = false)", "int", "an_bytes_read_int64", NULL, L_LINE, 0},
  {"bytes", "readUint64", "(position: int, big: bool = false)", "int", "an_bytes_read_uint64", NULL, L_LINE, 0},
  {"bytes", "readFloat32", "(position: int, big: bool = false)", "float", "an_bytes_read_float32", NULL, L_LINE, 0},
  {"bytes", "readFloat64", "(position: int, big: bool = false)", "float", "an_bytes_read_float64", NULL, L_LINE, 0},
  {"bytes", "addInt8", "(value: int)", NULL, "an_bytes_add1_int8", NULL, L_CHANGES | L_LINE, 0},
  {"bytes", "addUint8", "(value: int)", NULL, "an_bytes_add1_uint8", NULL, L_CHANGES | L_LINE, 0},
  {"bytes", "addInt16", "(value: int, big: bool = false)", NULL, "an_bytes_add_int16", NULL, L_CHANGES | L_LINE, 0},
  {"bytes", "addUint16", "(value: int, big: bool = false)", NULL, "an_bytes_add_uint16", NULL, L_CHANGES | L_LINE, 0},
  {"bytes", "addInt32", "(value: int, big: bool = false)", NULL, "an_bytes_add_int32", NULL, L_CHANGES | L_LINE, 0},
  {"bytes", "addUint32", "(value: int, big: bool = false)", NULL, "an_bytes_add_uint32", NULL, L_CHANGES | L_LINE, 0},
  {"bytes", "addInt64", "(value: int, big: bool = false)", NULL, "an_bytes_add_int64", NULL, L_CHANGES | L_LINE, 0},
  {"bytes", "addUint64", "(value: int, big: bool = false)", NULL, "an_bytes_add_uint64", NULL, L_CHANGES | L_LINE, 0},
  {"bytes", "addFloat32", "(value: float, big: bool = false)", NULL, "an_bytes_add_float32", NULL, L_CHANGES | L_LINE, 0},
  {"bytes", "addFloat64", "(value: float, big: bool = false)", NULL, "an_bytes_add_float64", NULL, L_CHANGES | L_LINE, 0},
  {"bytes", "setInt8", "(position: int, value: int)", NULL, "an_bytes_set1_int8", NULL, L_CHANGES | L_LINE, 0},
  {"bytes", "setUint8", "(position: int, value: int)", NULL, "an_bytes_set1_uint8", NULL, L_CHANGES | L_LINE, 0},
  {"bytes", "setInt16", "(position: int, value: int, big: bool = false)", NULL, "an_bytes_set_int16", NULL, L_CHANGES | L_LINE, 0},
  {"bytes", "setUint16", "(position: int, value: int, big: bool = false)", NULL, "an_bytes_set_uint16", NULL, L_CHANGES | L_LINE, 0},
  {"bytes", "setInt32", "(position: int, value: int, big: bool = false)", NULL, "an_bytes_set_int32", NULL, L_CHANGES | L_LINE, 0},
  {"bytes", "setUint32", "(position: int, value: int, big: bool = false)", NULL, "an_bytes_set_uint32", NULL, L_CHANGES | L_LINE, 0},
  {"bytes", "setInt64", "(position: int, value: int, big: bool = false)", NULL, "an_bytes_set_int64", NULL, L_CHANGES | L_LINE, 0},
  {"bytes", "setUint64", "(position: int, value: int, big: bool = false)", NULL, "an_bytes_set_uint64", NULL, L_CHANGES | L_LINE, 0},
  {"bytes", "setFloat32", "(position: int, value: float, big: bool = false)", NULL, "an_bytes_set_float32", NULL, L_CHANGES | L_LINE, 0},
  {"bytes", "setFloat64", "(position: int, value: float, big: bool = false)", NULL, "an_bytes_set_float64", NULL, L_CHANGES | L_LINE, 0},

  {"int", "format", "(decimals: int = 0)", "string", "an_format_int", "formatInt", L_LINE, 0},
  {"float", "format", "(decimals: int = 2)", "string", "an_format_float", "formatFloat", L_LINE, 0},
  {"decimal", "format", "(decimals: int = 2)", "string", "an_format_dec", "formatDec", L_LINE, 0},
  {"int", "money", "(sign: string, decimals: int = 2)", "string", "an_money_int", "moneyInt", L_LINE, 0},
  {"float", "money", "(sign: string, decimals: int = 2)", "string", "an_money_float", "moneyFloat", L_LINE, 0},
  {"decimal", "money", "(sign: string, decimals: int = 2)", "string", "an_money_dec", "moneyDec", L_LINE, 0},
  {"int", "toFixed", "(decimals: int)", "string", "an_fixed_int", "fixedInt", L_LINE, 0},
  {"float", "toFixed", "(decimals: int)", "string", "an_fixed_float", "fixedFloat", L_LINE, 0},
  {"decimal", "toFixed", "(decimals: int)", "string", "an_fixed_dec", "fixedDec", L_LINE, 0},
  {"float", "percent", "(decimals: int = 0)", "string", "an_percent_float", "percentFloat", L_LINE, 0},
  {"decimal", "percent", "(decimals: int = 0)", "string", "an_percent_dec", "percentDec", L_LINE, 0},

  {"list", "first", "()", "T?", "an_first", "first", L_PLACE, 0},
  {"list", "last", "()", "T?", "an_last", "last", L_PLACE, 0},
  {"list", "find", "(test: fn(T): bool)", "T?", "an_item_at", "find", L_PLACE | L_FIRST, 0},
  {"list", "findIndex", "(test: fn(T): bool)", "int?", "an_found_index", "findIndex", L_FIRST, 0},
  {"list", "any", "(test: fn(T): bool)", "bool", "an_found_any", "any", L_FIRST, 0},
  {"list", "all", "(test: fn(T): bool)", "bool", "an_found_none", "all", L_FIRST | L_NOT, 0},
  {"list", "count", "(test: fn(T): bool)", "int", "an_count", "count", L_KEYS, 0},
  {"list", "sort", "(by: fn(T): U = item, descending: bool = false)", "[T]", "an_sort", "sort", L_KEYS | L_LINE, NEEDS_ORDER},
  {"list", "reverse", "()", "[T]", "an_reverse", "reverse", 0, 0},
  {"list", "slice", "(start: int, end: int? = null)", "[T]", "an_list_slice", "listSlice", 0, 0},
  {"list", "indexOf", "(item: T)", "int?", "an_list_index", "listIndex", 0, NEEDS_EQUAL},
  {"list", "unique", "(by: fn(T): U = item)", "[T]", "an_unique", "unique", L_KEYS, NEEDS_EQUAL},
  {"list", "groupBy", "(by: fn(T): U)", "{U: [T]}", "an_group", "groupBy", L_TYPE | L_KEYS, NEEDS_KEY},
  {"list", "sum", "(by: fn(T): U = item)", "U", "an_sum_%s", "sum", L_KEYS | L_LINE, NEEDS_NUMBER},
  {"list", "average", "(by: fn(T): U = item)", "float?", "an_average_%s", "average", L_KEYS | L_LINE, NEEDS_NUMBER},
  {"list", "isEmpty", "()", "bool", "an_list_is_empty", "isEmpty", 0, 0},
  {"list", "random", "()", "T?", "an_random_pick", NULL, L_STD | L_PLACE, 0},
  {"list", "min", "(by: fn(T): U = item)", "T?", "an_least", "least", L_PLACE | L_KEYS, NEEDS_ORDER},
  {"list", "max", "(by: fn(T): U = item)", "T?", "an_most", "most", L_PLACE | L_KEYS, NEEDS_ORDER},
  {"list", "flat", "()", "T", "an_flat", "flat", L_TYPE, NEEDS_LIST},
  {"list", "insert", "(position: int, item: T)", NULL, "an_insert", "insert", L_CHANGES | L_LINE, 0},
  {"list", "addAll", "(items: [T])", NULL, "an_add_all", "addAll", L_CHANGES, 0},

  {"map", "values", "()", "[T]", "an_map_values", "values", L_TYPE, 0},
  {"map", "isEmpty", "()", "bool", "an_map_is_empty", "isEmpty", 0, 0},
  {"map", "merge", "(other: {K: T})", "{K: T}", "an_merge", "merge", 0, 0},

  {"set", "toList", "()", "[T]", "an_map_keys", "setList", L_TYPE, 0},
  {"set", "isEmpty", "()", "bool", "an_map_is_empty", "isEmpty", 0, 0},
  {"set", "joined", "(other: Set<T>)", "Set<T>", "an_set_joined", "setJoined", 0, 0},
  {"set", "common", "(other: Set<T>)", "Set<T>", "an_set_common", "setCommon", 0, 0},
  {"set", "without", "(other: Set<T>)", "Set<T>", "an_set_without", "setWithout", 0, 0},

  {"math", "round", "(number: N, decimals: int = 0)", "N", "an_round_%s", "round", L_LINE, 0},
  {"math", "floor", "(number: N)", "N", "an_floor_%s", "floor", L_LINE, 0},
  {"math", "ceil", "(number: N)", "N", "an_ceil_%s", "ceil", L_LINE, 0},
  {"math", "abs", "(number: N)", "N", "an_abs_%s", "abs", L_LINE, 0},
  {"math", "min", "(a: N, b: N)", "N", "an_min_%s", "min", 0, 0},
  {"math", "max", "(a: N, b: N)", "N", "an_max_%s", "max", 0, 0},
  {"math", "pow", "(number: N, power: N)", "N", "an_pow_%s", "pow", L_LINE, 0},
  {"math", "sqrt", "(number: float)", "float", "an_sqrt", "sqrt", L_LINE, 0},

  // `zone` is "utc", "local" (of the computer that runs it), or a difference such as "+05:00".
  {"time", "now", "()", "time", "an_time_now", "now", L_STD, 0},
  {"time", "today", "(zone: string = \"utc\")", "time", "an_time_today", "today", L_STD | L_LINE, 0},
  {"time", "tomorrow", "(zone: string = \"utc\")", "time", "an_time_tomorrow", "tomorrow", L_STD | L_LINE, 0},
  {"time", "yesterday", "(zone: string = \"utc\")", "time", "an_time_yesterday", "yesterday", L_STD | L_LINE, 0},
  {"time", "of", "(year: int, month: int, day: int, hour: int = 0, minute: int = 0, second: int = 0, zone: string = \"utc\")", "time", "an_time_of", "timeOf", L_STD | L_LINE, 0},
  {"time", "parse", "(text: string, pattern: string = \"\", zone: string = \"utc\")", "time", "an_time_parse", NULL, L_STD | L_LINE | L_FAILS, 0},
  {"time", "fromMilliseconds", "(milliseconds: int)", "time", "an_time_from_ms", "timeFromMs", L_LINE, 0},
  {"time", "toMilliseconds", "()", "int", "an_time_ms", "timeMs", 0, 0},
  {"time", "format", "(pattern: string = \"d MMM yyyy, HH:mm\", zone: string = \"utc\")", "string", "an_time_show", "timeFormat", L_STD | L_LINE, 0},
  {"time", "addSeconds", "(count: int)", "time", "an_add_seconds", "addSeconds", L_LINE, 0},
  {"time", "addMinutes", "(count: int)", "time", "an_add_minutes", "addMinutes", L_LINE, 0},
  {"time", "addHours", "(count: int)", "time", "an_add_hours", "addHours", L_LINE, 0},
  {"time", "addDays", "(count: int, zone: string = \"utc\")", "time", "an_zone_add_days", "addDays", L_STD | L_LINE, 0},
  {"time", "addWeeks", "(count: int, zone: string = \"utc\")", "time", "an_zone_add_weeks", "addWeeks", L_STD | L_LINE, 0},
  {"time", "addMonths", "(count: int, zone: string = \"utc\")", "time", "an_zone_add_months", "addMonths", L_STD | L_LINE, 0},
  {"time", "addYears", "(count: int, zone: string = \"utc\")", "time", "an_zone_add_years", "addYears", L_STD | L_LINE, 0},
  {"time", "secondsUntil", "(other: time)", "int", "an_seconds_until", "secondsUntil", 0, 0},
  {"time", "minutesUntil", "(other: time)", "int", "an_minutes_until", "minutesUntil", 0, 0},
  {"time", "hoursUntil", "(other: time)", "int", "an_hours_until", "hoursUntil", 0, 0},
  {"time", "daysUntil", "(other: time)", "int", "an_days_until", "daysUntil", 0, 0},
  {"time", "year", "(zone: string = \"utc\")", "int", "an_time_year", "timeYear", L_STD | L_LINE, 0},
  {"time", "month", "(zone: string = \"utc\")", "int", "an_time_month", "timeMonth", L_STD | L_LINE, 0},
  {"time", "day", "(zone: string = \"utc\")", "int", "an_time_day", "timeDay", L_STD | L_LINE, 0},
  {"time", "hour", "(zone: string = \"utc\")", "int", "an_time_hour", "timeHour", L_STD | L_LINE, 0},
  {"time", "minute", "(zone: string = \"utc\")", "int", "an_time_minute", "timeMinute", L_STD | L_LINE, 0},
  {"time", "second", "(zone: string = \"utc\")", "int", "an_time_second", "timeSecond", L_STD | L_LINE, 0},
  {"time", "millisecond", "(zone: string = \"utc\")", "int", "an_time_millisecond", "timeMillisecond", L_STD | L_LINE, 0},
  {"time", "dayOfYear", "(zone: string = \"utc\")", "int", "an_time_day_of_year", "dayOfYear", L_STD | L_LINE, 0},
  {"time", "weekOfYear", "(zone: string = \"utc\")", "int", "an_time_week_of_year", "weekOfYear", L_STD | L_LINE, 0},
  {"time", "daysInMonth", "(zone: string = \"utc\")", "int", "an_time_days_in_month", "daysInMonth", L_STD | L_LINE, 0},
  {"time", "quarter", "(zone: string = \"utc\")", "int", "an_time_quarter", "timeQuarter", L_STD | L_LINE, 0},
  {"time", "dayName", "(zone: string = \"utc\")", "string", "an_time_text_day_name", "dayNameText", L_STD | L_LINE, 0},
  {"time", "shortDay", "(zone: string = \"utc\")", "string", "an_time_text_short_day", "shortDayText", L_STD | L_LINE, 0},
  {"time", "monthName", "(zone: string = \"utc\")", "string", "an_time_text_month_name", "monthNameText", L_STD | L_LINE, 0},
  {"time", "shortMonth", "(zone: string = \"utc\")", "string", "an_time_text_short_month", "shortMonthText", L_STD | L_LINE, 0},
  {"time", "date", "(zone: string = \"utc\")", "string", "an_time_text_date", "dateText", L_STD | L_LINE, 0},
  {"time", "clock", "(zone: string = \"utc\")", "string", "an_time_text_clock", "clockText", L_STD | L_LINE, 0},
  {"time", "isLeapYear", "(zone: string = \"utc\")", "bool", "an_time_is_leap_year", "isLeapYear", L_STD | L_LINE, 0},
  {"time", "isWeekend", "(zone: string = \"utc\")", "bool", "an_time_is_weekend", "isWeekend", L_STD | L_LINE, 0},
  {"time", "isToday", "(zone: string = \"utc\")", "bool", "an_time_is_today", "isToday", L_STD | L_LINE, 0},
  {"time", "isTomorrow", "(zone: string = \"utc\")", "bool", "an_time_is_tomorrow", "isTomorrow", L_STD | L_LINE, 0},
  {"time", "isYesterday", "(zone: string = \"utc\")", "bool", "an_time_is_yesterday", "isYesterday", L_STD | L_LINE, 0},
  {"time", "isPast", "()", "bool", "an_time_is_past", "isPast", L_STD, 0},
  {"time", "isFuture", "()", "bool", "an_time_is_future", "isFuture", L_STD, 0},
  {"time", "ago", "()", "string", "an_time_ago", "timeAgo", L_STD, 0},
  {"time", "isSameDay", "(other: time, zone: string = \"utc\")", "bool", "an_time_is_same_day", "isSameDay", L_STD | L_LINE, 0},
  {"time", "startOfWeek", "(zone: string = \"utc\")", "time", "an_time_start_of_week", "startOfWeek", L_STD | L_LINE, 0},
  {"time", "startOfMonth", "(zone: string = \"utc\")", "time", "an_time_start_of_month", "startOfMonth", L_STD | L_LINE, 0},
  {"time", "startOfYear", "(zone: string = \"utc\")", "time", "an_time_start_of_year", "startOfYear", L_STD | L_LINE, 0},
  {"time", "endOfDay", "(zone: string = \"utc\")", "time", "an_time_end_of_day", "endOfDay", L_STD | L_LINE, 0},
  {"time", "endOfWeek", "(zone: string = \"utc\")", "time", "an_time_end_of_week", "endOfWeek", L_STD | L_LINE, 0},
  {"time", "endOfMonth", "(zone: string = \"utc\")", "time", "an_time_end_of_month", "endOfMonth", L_STD | L_LINE, 0},
  {"time", "endOfYear", "(zone: string = \"utc\")", "time", "an_time_end_of_year", "endOfYear", L_STD | L_LINE, 0},
  {"time", "monthsUntil", "(other: time, zone: string = \"utc\")", "int", "an_time_months_until", "monthsUntil", L_STD | L_LINE, 0},
  {"time", "yearsUntil", "(other: time, zone: string = \"utc\")", "int", "an_time_years_until", "yearsUntil", L_STD | L_LINE, 0},
  {"time", "weekday", "(zone: string = \"utc\")", "int", "an_time_weekday", "timeWeekday", L_STD | L_LINE, 0},
  {"time", "startOfDay", "(zone: string = \"utc\")", "time", "an_start_of_day", "startOfDay", L_STD | L_LINE, 0},

  {"a fake", "clock", "()", NULL, "an_fake_clock", NULL, L_STD, 0}, // use fake clock. See runtime/fakes.h
  {"a fake", "files", "()", NULL, "an_fake_files", NULL, L_STD | L_LINE, 0},
  {"a fake", "network", "()", NULL, "an_fake_network", NULL, L_STD, 0},
  {"a fake", "email", "()", NULL, "an_fake_email", NULL, L_STD, 0},
  {"a fake", "random", "()", NULL, "an_fake_random", NULL, L_STD, 0},
  {"clock", "forward", "(time: string)", NULL, "an_clock_forward", NULL, L_STD | L_LINE, 0},
  {"clock", "set", "(time: time)", NULL, "an_clock_set", NULL, L_STD | L_LINE, 0},
  {"network", "answer", "(url: string, text: string, status: int = 200, after: string = \"\")", NULL, "an_network_answer", NULL, L_STD | L_LINE, 0},
  {"network", "stop", "(url: string, reason: string = \"The other server was not found\")", NULL, "an_network_stop", NULL, L_STD | L_LINE, 0},
  {"network", "asked", "(url: string)", "int", "an_network_asked", NULL, L_STD, 0},
  {"email", "sent", "(to: string)", "int", "an_email_sent", NULL, L_STD | L_LINE, 0},
  {"email", "last", "()", "string", "an_email_last", NULL, L_STD | L_LINE, 0},
  {"random", "int", "(from: int, to: int)", "int", "an_random_int", NULL, L_STD | L_LINE, 0},
  {"random", "float", "()", "float", "an_random_float", NULL, L_STD, 0},
  {"random", "text", "(length: int)", "string", "an_random_text", NULL, L_STD | L_LINE, 0},
  {"random", "uuid", "()", "string", "an_random_uuid", NULL, L_STD, 0},
  {"random", "pick", "(list: [T])", "T?", "an_random_pick", NULL, L_STD | L_PLACE, 0},
  {"random", "shuffle", "(list: [T])", "[T]", "an_random_shuffle", NULL, L_STD, 0},

  // Only for the built-in file runtime/net.an, see is_group_here
  {"mark", "html", "(text: string)", "html", "an_mark_html", NULL, 0, 0}, // only for runtime/markdown.an
  {"mark", "missing", "()", NULL, "an_mark_missing", NULL, L_FAILS | L_LINE, 0},
  {"an action", "ask", "(text: string)", NULL, "an_action_ask", NULL, L_FAILS | L_LINE, 0}, // made by the parser, see ai_parse.h
  {"an action", "askSum", "(text: string, sum: decimal)", NULL, "an_action_ask_sum", NULL, L_FAILS | L_LINE, 0},
  {"aicore", "begin", "(most: int, limit: int, shares: string)", "int", "an_ai_begin", NULL, L_FAILS | L_LINE, 0}, // only for runtime/ai.an
  {"aicore", "end", "(most: int, real: int, shares: string)", NULL, "an_ai_end", NULL, 0, 0},
  {"aicore", "shares", "(company: int, department: int)", "string", "an_ai_shares", NULL, L_FAILS | L_LINE, 0},
  {"aicore", "halted", "()", "string?", "an_ai_halted", NULL, L_FAILS | L_LINE, 0},
  {"aicore", "note", "(line: string)", NULL, "an_ai_note", NULL, 0, 0},
  {"aicore", "company", "()", "int", "an_ai_company", NULL, L_LINE, 0},
  {"aicore", "may", "(path: string)", "bool", "an_ai_may", NULL, 0, 0},
  {"aicore", "path", "()", "string", "an_ai_path", NULL, 0, 0},
  {"aicore", "role", "()", "string", "an_ai_role", NULL, 0, 0},
  {"aicore", "mark", "(path: string)", "string", "an_ai_mark", NULL, L_STD, 0},
  {"aicore", "who", "()", "int", "an_ai_who", NULL, 0, 0},
  {"aicore", "practice", "()", "bool", "an_ai_practice", NULL, 0, 0},
  {"aicore", "teach", "(word: string, answer: string)", NULL, "an_ai_teach", NULL, 0, 0},
  {"aicore", "taught", "(question: string)", "string?", "an_ai_taught", NULL, 0, 0},
  {"talker", "open", "(id: string)", "string?", "an_talk_open", NULL, L_FAILS | L_LINE, 0}, // only for runtime/talk.an
  {"talker", "id", "()", "string", "an_talk_id", NULL, 0, 0},
  {"talker", "keep", "(lines: string)", NULL, "an_talk_keep", NULL, L_FAILS | L_LINE, 0},
  {"talker", "forget", "()", NULL, "an_talk_forget", NULL, 0, 0},
  {"talker", "say", "(event: string)", NULL, "an_talk_say", NULL, 0, 0},
  {"talker", "back", "(path: string)", NULL, "an_talk_back", NULL, 0, 0},
  {"talker", "who", "()", "int", "an_talk_who", NULL, 0, 0},
  {"talker", "person", "()", "string", "an_talk_person", NULL, 0, 0},
  {"talker", "taught", "(question: string)", "string?", "an_ai_taught", NULL, 0, 0},
  {"talker", "tools", "(names: string)", "string", "an_talk_tools", NULL, L_FAILS | L_LINE, 0},
  {"talker", "call", "(name: string, inputs: string, yes: string)", "[string]", "an_talk_call", NULL, L_TYPE | L_LINE | L_WAITS, 0},
  {"talker", "take", "(who: string, whoLimit: int, app: string, appLimit: int, limit: int, into: int, out: int)", "int", "an_talk_take", NULL, L_FAILS | L_LINE, 0},
  {"talker", "give", "(who: string, app: string, most: int, real: int)", NULL, "an_talk_give", NULL, 0, 0},
  {"talker", "ask", "(address: string, key: string, beta: string, body: string, who: string, app: string, most: int, into: int, out: int)", "string", "an_talk_ask", NULL, L_FAILS | L_LINE | L_WAITS, 0},
  {"talker", "here", "()", "bool", "an_talk_is_here", NULL, 0, 0},
  {"talker", "halt", "(id: string)", NULL, "an_talk_halt", NULL, 0, 0},
  {"talker", "stopped", "()", "bool", "an_talk_stopped", NULL, 0, 0},
  {"worker", "who", "()", "int", "an_work_who", NULL, 0, 0}, // only for runtime/work.an
  {"worker", "user", "(email: string)", "int", "an_work_user", NULL, L_LINE, 0},
  {"worker", "company", "(person: int)", "int", "an_work_company", NULL, L_LINE, 0},
  {"worker", "rights", "(name: string)", "int", "an_work_rights", NULL, L_LINE, 0},
  {"worker", "about", "(name: string)", "[string]", "an_work_about", NULL, L_TYPE, 0},
  {"worker", "names", "()", "[string]", "an_work_names", NULL, L_TYPE, 0},
  {"worker", "visit", "(name: string, inputs: string, kept: string, step: int, id: int, person: int, approved: string)", "[string]", "an_work_visit_step", NULL, L_TYPE | L_LINE | L_WAITS, 0},
  {"worker", "second", "(tool: string)", "[string]", "an_work_second", NULL, L_TYPE, 0},
  {"worker", "role", "(person: int)", "string", "an_work_role", NULL, L_LINE, 0},
  {"worker", "sum", "()", "string", "an_work_sum", NULL, 0, 0},
  {"worker", "waits", "(answer: string)", NULL, "an_work_waits", NULL, L_FAILS | L_LINE, 0},
  {"worker", "add", "(job: string, id: int, step: int)", NULL, "an_work_add", NULL, L_FAILS | L_LINE, 0},
  {"worker", "now", "()", NULL, "an_work_now", NULL, L_WAITS, 0},
  {"worker", "id", "()", "int", "an_work_id", NULL, 0, 0},
  {"worker", "approved", "()", "string", "an_work_approved", NULL, 0, 0},
  {"worker", "ask", "(question: string)", NULL, "an_work_wait", NULL, 0, 0},
  {"worker", "more", "()", NULL, "an_work_more", NULL, 0, 0},
  {"worker", "rest", "(seen: int)", NULL, "an_work_rest", NULL, 0, 0},
  {"worker", "kind", "(tool: string)", "string", "an_work_kind", NULL, 0, 0},
  {"worker", "turns", "(name: string)", "int", "an_work_turns", NULL, 0, 0},
  {"worker", "size", "(path: string)", "int", "an_work_size", NULL, 0, 0},
  {"worker", "path", "()", "string", "an_work_path", NULL, 0, 0},
  {"talker", "looks", "()", NULL, "an_talk_only_looks", NULL, 0, 0},
  {"ground", "act", "(what: string, root: string, name: string, toRoot: string, to: string, data: string)", "string", "an_ground_act", NULL, L_WAITS, 0}, // only for runtime/system.an
  {"ground", "look", "(what: string, root: string, name: string)", "string", "an_ground_look", NULL, L_FAILS | L_LINE | L_WAITS, 0},
  {"ground", "part", "(root: string, name: string, from: int, most: int)", "bytes", "an_ground_part", NULL, L_FAILS | L_LINE | L_WAITS, 0},
  {"ground", "zip", "(root: string, paths: [string], names: [string], toRoot: string, to: string)", "string", "an_ground_zip", NULL, L_WAITS, 0},
  {"ground", "program", "(name: string, values: [string], root: string, folder: string, seconds: int)", "string", "an_ground_program", NULL, L_FAILS | L_LINE | L_WAITS, 0},
  {"ground", "facts", "(roots: [string])", "string", "an_ground_facts", NULL, 0, 0},
  {"ground", "text", "(data: bytes)", "string?", "an_ground_text", NULL, 0, 0},
  {"ground", "odd", "(text: string)", "bool", "an_ground_is_odd", NULL, 0, 0},
  {"ground", "hidden", "(name: string)", "bool", "an_ground_is_hidden", NULL, 0, 0},
  {"ground", "anyCase", "()", "bool", "an_ground_any_case", NULL, 0, 0},
  {"ground", "admin", "()", "bool", "an_ground_admin", NULL, 0, 0},
  {"ground", "testing", "()", "bool", "an_ai_practice", NULL, 0, 0},
  {"ground", "start", "()", NULL, "an_ground_start", NULL, 0, 0},
  {"ground", "hold", "()", "bool", "an_ground_hold", NULL, 0, 0},
  {"ground", "free", "()", NULL, "an_ground_let_go", NULL, 0, 0},
  {"sock", "connect", "(host: string, port: int, seconds: int, safe: bool)", "int", "an_sock_connect", NULL, L_FAILS | L_LINE | L_WAITS, 0},
  {"sock", "read", "(id: int, seconds: int)", "bytes", "an_sock_read", NULL, L_FAILS | L_LINE | L_WAITS, 0},
  {"sock", "write", "(id: int, data: bytes)", NULL, "an_sock_write", NULL, L_FAILS | L_LINE | L_WAITS, 0},
  {"sock", "listen", "(port: int, address: string)", "int", "an_sock_listen", NULL, L_FAILS | L_LINE, 0},
  {"sock", "accept", "(id: int, seconds: int)", "int", "an_sock_accept", NULL, L_FAILS | L_LINE | L_WAITS, 0},
  {"sock", "serve", "(id: int, most: int, work: handler)", NULL, "an_sock_serve", NULL, L_FAILS | L_LINE | L_WAITS, 0},
  {"sock", "openUdp", "(port: int, address: string)", "int", "an_sock_udp", NULL, L_FAILS | L_LINE, 0},
  {"sock", "send", "(id: int, host: string, port: int, data: bytes)", NULL, "an_sock_send", NULL, L_FAILS | L_LINE | L_WAITS, 0},
  {"sock", "receive", "(id: int, seconds: int)", "bytes", "an_sock_receive", NULL, L_FAILS | L_LINE | L_WAITS, 0},
  {"sock", "port", "(id: int)", "int", "an_sock_port", NULL, 0, 0},
  {"sock", "address", "(id: int)", "string", "an_sock_from", NULL, 0, 0},
  {"sock", "close", "(id: int)", NULL, "an_sock_close", NULL, 0, 0},
  {"sock", "lineEnd", "(data: bytes, from: int)", "int?", "an_sock_line_end", NULL, 0, 0},
  {"sock", "part", "(data: bytes, start: int, end: int)", "bytes", "an_sock_part", NULL, 0, 0},
  {"sock", "key", "()", "string", "an_sock_key", NULL, 0, 0},
  {"sock", "answer", "(key: string)", "string", "an_sock_answer", NULL, 0, 0},
  {"sock", "frame", "(kind: int, data: bytes)", "bytes", "an_sock_frame", NULL, 0, 0},
  {"sock", "joined", "(a: bytes, b: bytes)", "bytes", "an_sock_joined", NULL, 0, 0},

  // Only for runtime/storage.an: large files in parts
  {"disk", "look", "(path: string)", "[int]", "an_disk_look", NULL, L_TYPE | L_FAILS | L_LINE | L_WAITS, 0},
  {"disk", "part", "(path: string, from: int, size: int)", "bytes", "an_disk_part", NULL, L_FAILS | L_LINE | L_WAITS, 0},
  {"disk", "hash", "(data: bytes)", "string", "an_disk_hash", NULL, L_FAILS | L_LINE | L_WAITS, 0},
  {"disk", "start", "(path: string)", "int", "an_disk_start", NULL, L_FAILS | L_LINE | L_WAITS, 0},
  {"disk", "add", "(id: int, path: string, data: bytes)", NULL, "an_disk_add", NULL, L_FAILS | L_LINE | L_WAITS, 0},
  {"disk", "done", "(id: int, path: string)", NULL, "an_disk_done", NULL, L_FAILS | L_LINE | L_WAITS, 0},
  {"disk", "drop", "(id: int)", NULL, "an_disk_drop", NULL, 0, 0},

  {"base64", "encode", "(text: string)", "string", "an_base64_encode", "base64Encode", 0, 0},
  {"base64", "decode", "(text: string)", "string", "an_base64_decode", "base64Decode", L_FAILS | L_LINE, 0},
  {"base64", "toBytes", "(text: string)", "bytes", "an_base64_to_bytes", NULL, L_FAILS | L_LINE, 0},
  {"url", "encode", "(text: string)", "string", "an_url_encode", "urlEncode", 0, 0},
  {"url", "decode", "(text: string)", "string", "an_url_decode", "urlDecode", L_FAILS | L_LINE, 0},
  {"hash", "sha256", "(text: string)", "string", "an_hash_sha256", NULL, L_STD, 0},
  {"hash", "hmac", "(text: string, key: string)", "string", "an_hash_hmac", NULL, L_STD, 0},
  {"hash", "sha256Bytes", "(data: bytes)", "bytes", "an_hash_sha256_bytes", NULL, L_STD, 0},
  {"hash", "hmacBytes", "(data: bytes, key: bytes)", "bytes", "an_hash_hmac_bytes", NULL, L_STD, 0},
  {"hash", "signRsa", "(data: bytes, key: string)", "bytes", "an_hash_sign_rsa", NULL, L_STD | L_FAILS | L_LINE, 0},
  {"hash", "same", "(a: string, b: string)", "bool", "an_hash_same", NULL, L_STD, 0},
  {"csv", "read", "(text: string, separator: string = \",\")", "[[string]]", "an_csv_read", NULL, L_TYPE | L_FAILS | L_LINE, 0},
  {"csv", "write", "(rows: [[string]], separator: string = \",\")", "string", "an_csv_write", NULL, L_LINE, 0},

  {"string", "compress", "()", "bytes", "an_compress", NULL, L_LINE, 0},
  {"bytes", "compress", "()", "bytes", "an_compress", NULL, L_LINE, 0},
  {"bytes", "expand", "(max: string = \"50 mb\")", "bytes", "an_expand_bytes", NULL, L_FAILS | L_LINE, 0},
  {"zip", "make", "(path: string, files: [string], password: string = \"\")", NULL, "an_zip_make", NULL, L_FAILS | L_LINE | L_WAITS | L_STD, 0},
  {"zip", "list", "(path: string)", "[string]", "an_zip_list", NULL, L_TYPE | L_FAILS | L_LINE | L_WAITS | L_STD, 0},
  {"zip", "read", "(path: string, name: string, max: string = \"50 mb\", password: string = \"\")", "bytes", "an_zip_read", NULL, L_FAILS | L_LINE | L_WAITS | L_STD, 0},
  {"zip", "open", "(path: string, to: string, max: string = \"500 mb\", maxFiles: int = 10000, password: string = \"\")", NULL, "an_zip_open", NULL, L_FAILS | L_LINE | L_WAITS | L_STD, 0},
  {"excel", "rows", "(path: string, sheet: string = \"\", max: string = \"100 mb\")", "[[string]]", "an_excel_rows", NULL, L_TYPE | L_FAILS | L_LINE | L_WAITS | L_STD, 0}, // for the others, see excel_check.h
  {"excel", "sheets", "(path: string)", "[string]", "an_excel_sheets", NULL, L_TYPE | L_FAILS | L_LINE | L_WAITS | L_STD, 0},
  {"word", "read", "(path: string, max: string = \"50 mb\")", "string", "an_word_read", NULL, L_FAILS | L_LINE | L_WAITS | L_STD, 0},
  {"word", "fill", "(path: string, values: {string: string}, to: string, max: string = \"50 mb\")", NULL, "an_word_fill", NULL, L_FAILS | L_LINE | L_WAITS | L_STD, 0},
  {"pdf", "read", "(path: string, max: string = \"100 mb\")", "[string]", "an_pdf_read", NULL, L_TYPE | L_FAILS | L_LINE | L_WAITS | L_STD, 0},
  {"pdf", "from", "(data: bytes, max: string = \"100 mb\")", "[string]", "an_pdf_from", NULL, L_TYPE | L_FAILS | L_LINE | L_WAITS | L_STD, 0},
  {"pdf", "shrink", "(path: string, to: string, maxSide: int = 1600, quality: int = 70, max: string = \"100 mb\")", NULL, "an_pdf_shrink", NULL, L_FAILS | L_LINE | L_WAITS | L_STD, 0},
};
#define LIBRARY_COUNT (int)(sizeof library / sizeof *library)

// items[1..3] and text[1..3]. They have no name that a program can write, so they are not in the table.
const LibFn *library_part(const Type *t) {
  static const LibFn text = {"string", "..", "(start: int, last: int)", "string", "an_text_part", "textPart", 0, 0};
  static const LibFn list = {"list", "..", "(start: int, last: int)", "[T]", "an_list_part", "listPart", 0, 0};
  static const LibFn bytes = {"bytes", "..", "(start: int, last: int)", "bytes", "an_bytes_part", NULL, 0, 0};
  return t->kind == TY_STRING ? &text : t->kind == TY_LIST ? &list : t->kind == TY_BYTES ? &bytes : NULL;
}

// Bytes(), Bytes(size) and Bytes([1, 2])
const LibFn *library_new_bytes(int kind) {
  static const LibFn made[] = {
    {"bytes", "Bytes", "()", "bytes", "an_bytes_new", NULL, 0, 0},
    {"bytes", "Bytes", "(size: int)", "bytes", "an_bytes_zeros", NULL, L_LINE, 0},
    {"bytes", "Bytes", "(items: [int])", "bytes", "an_bytes_of", NULL, L_LINE, 0},
  };
  return &made[kind];
}

// start with { day: 1, hour: 9 }. An input that is not given is the last number.
const LibFn *library_with(void) {
#define NOT_GIVEN "int = 9007199254740991"
  static const LibFn with = {"time", "with", "(year: " NOT_GIVEN ", month: " NOT_GIVEN ", day: " NOT_GIVEN ", hour: " NOT_GIVEN ", minute: " NOT_GIVEN ", second: " NOT_GIVEN ", zone: string = \"utc\")", "time", "an_time_with", "timeWith", L_STD | L_LINE, 0};
#undef NOT_GIVEN
  return &with;
}

// time.now, start.year, start.dayName: nothing must be given, so it also works without brackets.
bool library_without_brackets(const LibFn *f) { return !strcmp(f->on, "time") && (!strcmp(f->inputs, "()") || !strcmp(f->inputs, "(zone: string = \"utc\")")); }

const char *library_set_usage(const LibFn *f) {
  static const char *const all[][2] = {{"year", "time.year(2027)"}, {"month", "time.month(12)"}, {"day", "time.day(31)"}, {"hour", "time.hour(9)"}, {"minute", "time.minute(30)"}, {"second", "time.second(0)"}, {"date", "time.date(2026, 12, 31)"}, {"clock", "time.clock(9, 30)"}};
  for (size_t i = 0; !strcmp(f->on, "time") && i < sizeof all / sizeof *all; i++) if (!strcmp(all[i][0], f->name)) return all[i][1];
  return NULL;
}

const LibFn *library_at(int i) { return i < LIBRARY_COUNT ? &library[i] : NULL; }

const char *library_on(const Type *t) {
  switch (t->kind) {
    case TY_STRING: return "string";
    case TY_BYTES: return "bytes";
    case TY_LIST: return "list";
    case TY_MAP: return "map";
    case TY_SET: return "set";
    case TY_INT: return "int";
    case TY_FLOAT: return "float";
    case TY_DECIMAL: return "decimal";
    case TY_TIME: return "time";
    default: return NULL;
  }
}

const char *library_group(int i) {
  static const char *const groups[] = {"math", "time", "random", "base64", "url", "hash", "csv", "log", "zip", "excel", "word", "pdf", "clock", "network"};
  return i < (int)(sizeof groups / sizeof *groups) ? groups[i] : NULL;
}

bool is_library_group(const char *name) {
  for (int i = 0; library_group(i); i++)
    if (!strcmp(library_group(i), name)) return true;
  return !strcmp(name, "a fake") || !strcmp(name, "sock") || !strcmp(name, "disk") || !strcmp(name, "mark") || !strcmp(name, "aicore") || !strcmp(name, "talker") || !strcmp(name, "ground") || !strcmp(name, "worker") || !strcmp(name, "an action");
}

const LibFn *find_library(const char *on, const char *name) {
  for (int i = 0; on && i < LIBRARY_COUNT; i++)
    if (!strcmp(library[i].on, on) && !strcmp(library[i].name, name)) return &library[i];
  return NULL;
}

// time.now, time.of and others that make a time are written on the word `time`, not on a value.
bool library_on_value(const LibFn *f) {
  static const char *const makers[] = {"now", "today", "tomorrow", "yesterday", "of", "parse", "fromMilliseconds"};
  if (strcmp(f->on, "time")) return !is_library_group(f->on);
  for (size_t i = 0; i < sizeof makers / sizeof *makers; i++)
    if (!strcmp(makers[i], f->name)) return false;
  return true;
}

// ---------- Reading the table ----------

// Copies up to `end` or `,` that is not inside brackets or quotes.
static const char *piece(const char **at, char end) {
  const char *p = *at;
  int depth = 0;
  bool quoted = false;
  for (; *p && (depth || quoted || (*p != end && *p != ',')); p++) {
    if (*p == '"') quoted = !quoted;
    else if (!quoted) depth += (strchr("([{", *p) != NULL) - (strchr(")]}", *p) != NULL);
  }
  const char *start = *at, *stop = p;
  while (stop > start && stop[-1] == ' ') stop--;
  *at = p;
  return text_copy(start, (size_t)(stop - start));
}

LibInput *library_inputs(const LibFn *f, int *count) {
  LibInput *inputs = mem(sizeof *inputs * 8);
  int n = 0;
  for (const char *p = f->inputs + 1; *p && *p != ')'; n++) {
    size_t len = strcspn(p, ":");
    inputs[n].name = text_copy(p, len);
    p += len + 2;
    const char *rest = p, *all = piece(&rest, ')'), *equal = strstr(all, " = ");
    inputs[n].type = equal ? text_copy(all, (size_t)(equal - all)) : all;
    inputs[n].fallback = equal ? equal + 3 : NULL;
    p = *rest == ',' ? rest + 2 : rest;
  }
  *count = n;
  return inputs;
}

static Type *read_type(const char **p, const LibTypes *types) {
  static Type *ids[] = {&type_int};
  Type *t = NULL;
  if (**p == '[') {
    ++*p;
    bool same = **p == 'T' && types->list;
    t = list_of(read_type(p, types));
    if (same) t = types->list; // it can be a [uint16]
    ++*p; // ]
  } else if (**p == '{') {
    ++*p;
    Type *key = read_type(p, types);
    *p += 2; // ": "
    t = map_of(key, read_type(p, types));
    ++*p; // }
  } else if (!strncmp(*p, "Set<", 4)) {
    *p += 4;
    t = set_of(read_type(p, types));
    ++*p; // >
  } else {
    const struct { const char *name; Type *type; } names[] = {
      {"int", &type_int}, {"float", &type_float}, {"decimal", &type_decimal}, {"bool", &type_bool}, {"string", &type_string}, {"bytes", &type_bytes}, {"time", &type_time}, {"html", &type_html},
      {"T", types->t}, {"K", types->k}, {"U", types->u}, {"N", types->n}};
    size_t len = strcspn(*p, "?]}>: )");
    for (size_t i = 0; i < sizeof names / sizeof *names; i++)
      if (strlen(names[i].name) == len && !strncmp(names[i].name, *p, len)) t = names[i].type;
    *p += len;
  }
  if (!t && !strncmp(*p - 7, "handler", 7)) t = async_fn_type(ids, 1, &type_nothing, true);
  if (!t) t = &type_error;
  if (**p == '?') ++*p, t = optional_of(t);
  return t;
}

Type *library_type(const char *text, const LibTypes *types) { return text ? read_type(&text, types) : &type_nothing; }

// Such as: text.padStart(length, fill)
const char *library_usage(const LibFn *f) {
  int count;
  LibInput *inputs = library_inputs(f, &count);
  Buf b = {0};
  const char *on = !library_on_value(f) ? f->on : !strcmp(f->on, "string") ? "text" : strstr("int float decimal", f->on) ? "number" : f->on;
  if (library_without_brackets(f)) return library_set_usage(f) ? text_format("%s.%s, and to set it: %s", on, f->name, library_set_usage(f)) : text_format("%s.%s", on, f->name);
  buf_format(&b, "%s%s.%s(", f->flags & L_WAITS ? "try await " : "", on, f->name);
  for (int i = 0; i < count; i++) {
    bool is_fn = !strncmp(inputs[i].type, "fn", 2);
    if (is_fn) buf_format(&b, "%s", strstr(inputs[i].type, "bool") ? "(item) => item > 2" : "(item) => item.name");
    else if (inputs[i].fallback && (!strncmp(inputs[0].type, "fn", 2) || !strcmp(inputs[i].type, "bool") || f->flags & L_WAITS || !strcmp(inputs[i].name, "max"))) buf_format(&b, "%s%s: %s", i ? ", " : "", inputs[i].name, !strcmp(inputs[i].type, "bool") ? "true" : inputs[i].fallback);
    else buf_format(&b, "%s%s", i ? ", " : "", inputs[i].name);
  }
  buf_text(&b, ")");
  return b.data;
}

const char *library_names(const char *group) {
  Buf b = {0};
  const char *last = NULL;
  if (!strcmp(group, "log")) return "info, warn and error";
  if (!strcmp(group, "excel")) return "read, from, rows, sheets, write and toBytes";
  for (int i = 0; i < LIBRARY_COUNT; i++) {
    if (strcmp(library[i].on, group) || library_on_value(&library[i]) || !strcmp(library[i].name, "goOutside")) continue; // only for asaan/login
    if (last) buf_format(&b, "%s%s", b.len ? ", " : "", last);
    last = library[i].name;
  }
  buf_format(&b, "%s%s", b.len ? " and " : "", last);
  return b.data;
}

// ---------- Names of PHP and JavaScript ----------

static const struct { const char *on, *name, *help; } others[] = {
  {"bytes", "size", "bytes.length"}, {"bytes", "len", "bytes.length"}, {"bytes", "count", "bytes.length"}, {"bytes", "toString", "try bytes.toText()"}, {"bytes", "decode", "try bytes.toText()"},
  {"bytes", "add", "bytes.addUint8(value), or: bytes.addBytes(part)"}, {"bytes", "push", "bytes.addUint8(value)"}, {"bytes", "append", "bytes.addBytes(part)"}, {"bytes", "write", "bytes.addUint8(value), or: bytes.addBytes(part)"}, {"bytes", "concat", "bytes.addBytes(part)"},
  {"bytes", "addAll", "bytes.addBytes(part)"}, {"bytes", "subarray", "bytes.slice(start, end)"}, {"bytes", "at", "bytes[position]"}, {"bytes", "get", "bytes[position]"}, {"bytes", "readByte", "bytes[position]"}, {"bytes", "addByte", "bytes.addUint8(value)"},
  {"bytes", "getUint8", "bytes[position]"}, {"bytes", "hex", "bytes.toHex()"}, {"bytes", "done", "Remove it. The bytes are ready to use"}, {"bytes", "readInt", "bytes.readInt32(position)"}, {"bytes", "readFloat", "bytes.readFloat32(position)"},
  {"string", "encode", "text.toBytes()"}, {"string", "gzip", "text.compress()"}, {"string", "zip", "text.compress()"}, {"string", "deflate", "text.compress()"}, {"string", "expand", "try data.expand(). It is for bytes"},
  {"bytes", "gzip", "bytes.compress()"}, {"bytes", "zip", "bytes.compress()"}, {"bytes", "deflate", "bytes.compress()"}, {"bytes", "gunzip", "try bytes.expand()"}, {"bytes", "unzip", "try bytes.expand()"}, {"bytes", "decompress", "try bytes.expand()"}, {"bytes", "uncompress", "try bytes.expand()"}, {"bytes", "inflate", "try bytes.expand()"},
  {"zip", "extract", "try await zip.open(\"photos.zip\", to: \"photos\")"}, {"zip", "unzip", "try await zip.open(\"photos.zip\", to: \"photos\")"}, {"zip", "create", "try await zip.make(\"photos.zip\", [\"photos\"])"}, {"zip", "write", "try await zip.make(\"photos.zip\", [\"photos\"])"}, {"zip", "add", "try await zip.make(\"photos.zip\", [\"a.jpg\", \"b.jpg\"]), with all files at once"}, {"zip", "files", "try await zip.list(\"photos.zip\")"},
  {"excel", "save", "try await excel.write(\"orders.xlsx\", orders)"}, {"excel", "open", "try await excel.read<Product>(\"products.xlsx\")"}, {"excel", "load", "try await excel.read<Product>(\"products.xlsx\")"},
  {"pdf", "text", "let pages = try await pdf.read(\"bill.pdf\")"}, {"pdf", "open", "let pages = try await pdf.read(\"bill.pdf\")"}, {"pdf", "load", "let pages = try await pdf.read(\"bill.pdf\")"}, {"pdf", "pages", "let pages = try await pdf.read(\"bill.pdf\")"},
  {"pdf", "write", "let doc = Pdf(\"Invoice\")"}, {"pdf", "new", "let doc = Pdf(\"Invoice\")"}, {"pdf", "save", "let doc = Pdf(\"Invoice\")"},
  {"word", "text", "try await word.read(\"letter.docx\")"}, {"word", "open", "try await word.read(\"letter.docx\")"}, {"word", "write", "try await word.fill(\"letter.docx\", {\"name\": \"Ali\"}, to: \"ali.docx\")"}, {"word", "replace", "try await word.fill(\"letter.docx\", {\"name\": \"Ali\"}, to: \"ali.docx\")"},
  {NULL, "gzencode", "text.compress()"}, {NULL, "gzcompress", "text.compress()"}, {NULL, "gzdecode", "try data.expand()"}, {NULL, "gzuncompress", "try data.expand()"}, {NULL, "ZipArchive", "try await zip.make(\"photos.zip\", [\"photos\"])"},
  {"string", "size", "text.length"}, {"string", "len", "text.length"}, {"string", "count", "text.length"},
  {"string", "toUpperCase", "text.upper()"}, {"string", "toLowerCase", "text.lower()"}, {"string", "strtoupper", "text.upper()"}, {"string", "strtolower", "text.lower()"},
  {"string", "includes", "text.contains(part)"}, {"string", "has", "text.contains(part)"}, {"string", "replaceAll", "text.replace(old, new). It replaces all of them"},
  {"string", "substring", "text.slice(start, end)"}, {"string", "substr", "text.slice(start, end)"}, {"string", "at", "text.slice(position, position + 1)"}, {"string", "charAt", "text.slice(position, position + 1)"},
  {"string", "match", "text.matches(pattern)"}, {"string", "test", "text.matches(pattern)"}, {"string", "matchAll", "text.findAll(pattern)"}, {"string", "search", "text.indexOf(part)"},
  {"string", "concat", "\"{first}{second}\""}, {"string", "explode", "text.split(\",\")"}, {"string", "toNumber", "int(text), float(text) or decimal(text)"}, {"string", "parseInt", "int(text)"}, {"string", "empty", "text.isEmpty()"}, {"string", "isNumeric", "text.isNumber()"},
  {"string", "ucfirst", "text.capitalize()"}, {"string", "trimLeft", "text.trimStart()"}, {"string", "trimRight", "text.trimEnd()"}, {"string", "ltrim", "text.trimStart()"}, {"string", "rtrim", "text.trimEnd()"},
  {"string", "reverse", "text.split(\"\").reverse().join(\"\"). It can break letters that are made of several characters, such as flags"},
  {"list", "push", "list.add(item)"}, {"list", "append", "list.add(item)"}, {"list", "concat", "list.addAll(items)"}, {"list", "extend", "list.addAll(items)"},
  {"list", "size", "list.length"}, {"list", "len", "list.length"}, {"list", "pop", "list.last(), and then list.remove(list.length - 1)"}, {"list", "shift", "list.first(), and then list.remove(0)"},
  {"list", "unshift", "list.insert(0, item)"}, {"list", "prepend", "list.insert(0, item)"}, {"list", "splice", "list.remove(position) or list.insert(position, item)"},
  {"list", "includes", "list.contains(item)"}, {"list", "has", "list.contains(item)"}, {"list", "some", "list.any((item) => item > 2)"}, {"list", "every", "list.all((item) => item > 2)"},
  {"list", "forEach", "for item in list { }"}, {"list", "each", "for item in list { }"}, {"list", "reduce", "list.sum((item) => item.price), or a loop: for item in list { }"},
  {"list", "implode", "list.join(\", \")"}, {"list", "sortBy", "list.sort((item) => item.name)"}, {"list", "take", "list.slice(0, 10)"}, {"list", "limit", "list.slice(0, 10)"}, {"list", "skip", "list.slice(10)"}, {"list", "drop", "list.slice(10)"}, {"list", "toSorted", "list.sort()"}, {"list", "toReversed", "list.reverse()"}, {"list", "at", "list.get(position)"},
  {"list", "empty", "list.isEmpty()"}, {"list", "avg", "list.average()"}, {"list", "mean", "list.average()"}, {"list", "distinct", "list.unique()"}, {"list", "flatten", "list.flat()"}, {"list", "group", "list.groupBy((item) => item.kind)"}, {"list", "where", "list.filter((item) => item > 2)"}, {"list", "delete", "list.remove(position)"},
  {"map", "size", "map.length"}, {"map", "count", "map.length"}, {"map", "delete", "map.remove(key)"}, {"map", "contains", "map.has(key)"}, {"map", "includes", "map.has(key)"},
  {"map", "add", "map[key] = value"}, {"map", "put", "map[key] = value"}, {"map", "entries", "for key, value in map { }"}, {"map", "forEach", "for key, value in map { }"}, {"map", "items", "for key, value in map { }"},
  {"set", "size", "set.length"}, {"set", "count", "set.length"}, {"set", "delete", "set.remove(value)"}, {"set", "contains", "set.has(value)"}, {"set", "includes", "set.has(value)"}, {"set", "forEach", "for value in set { }"},
  {"set", "union", "set.joined(other)"}, {"set", "intersection", "set.common(other)"}, {"set", "difference", "set.without(other)"}, {"set", "values", "set.toList()"}, {"set", "map", "set.toList().map((item) => item)"}, {"set", "filter", "set.toList().filter((item) => item > 2)"},
  {"set", "sort", "set.toList().sort()"}, {"set", "join", "set.toList().join(\", \")"}, {"set", "merge", "set.joined(other)"}, {"set", "addAll", "set = set.joined(other)"},
  {"time", "getTime", "time.toMilliseconds()"}, {"time", "getFullYear", "time.year"}, {"time", "getMonth", "time.month. January is 1"}, {"time", "getDate", "time.day"}, {"time", "getDay", "time.weekday. Monday is 1"}, {"time", "getHours", "time.hour"},
  {"time", "toISOString", "\"{time}\""}, {"time", "modify", "time.addDays(count)"}, {"time", "add", "time.addDays(count)"}, {"time", "diff", "time.daysUntil(other)"}, {"time", "today", "time.today, or for a value: value.startOfDay"}, {"time", "tomorrow", "time.tomorrow, or for a value: value.addDays(1)"}, {"time", "yesterday", "time.yesterday, or for a value: value.addDays(-1)"}, {"time", "now", "time.now"},
  {"time", "set", "value.day(1), value.hour(9) or value.date(2026, 12, 31)"}, {"time", "setDay", "value.day(1)"}, {"time", "setMonth", "value.month(1)"}, {"time", "setYear", "value.year(2027)"}, {"time", "setHours", "value.hour(9)"},
  {"time", "week", "time.weekOfYear"}, {"time", "dayNumber", "time.day, time.weekday (Monday is 1) or time.dayOfYear"}, {"time", "weekdayName", "time.dayName"}, {"time", "age", "birthday.yearsUntil(time.now)"}, {"time", "timeAgo", "time.ago"}, {"time", "fromNow", "time.ago"}, {"time", "toDateString", "time.date"},
  {"int", "toString", "string(number)"}, {"float", "toString", "string(number)"}, {"decimal", "toString", "string(number)"}, {"int", "toLocaleString", "number.format()"}, {"float", "toLocaleString", "number.format()"}, {"decimal", "toLocaleString", "number.format()"},
  {"int", "round", "round(number)"}, {"float", "round", "round(number)"}, {"decimal", "round", "round(number)"}, {"math", "random", "random.float(), or random.int(1, 6)"}, {"math", "trunc", "int(number)"},
  {"random", "string", "random.text(20)"}, {"random", "choice", "random.pick(list)"}, {"random", "range", "random.int(from, to)"}, {"log", "warning", "log.warn(\"message\")"}, {"log", "debug", "log.info(\"message\")"},

  {NULL, "strlen", "text.length"}, {NULL, "mb_strlen", "text.length"}, {NULL, "count", "list.length"}, {NULL, "sizeof", "list.length"}, {NULL, "len", "list.length"},
  {NULL, "explode", "text.split(\",\")"}, {NULL, "implode", "list.join(\", \")"}, {NULL, "join", "list.join(\", \")"}, {NULL, "trim", "text.trim()"}, {NULL, "ltrim", "text.trimStart()"}, {NULL, "rtrim", "text.trimEnd()"},
  {NULL, "strtoupper", "text.upper()"}, {NULL, "strtolower", "text.lower()"}, {NULL, "ucfirst", "text.capitalize()"}, {NULL, "str_replace", "text.replace(old, new)"}, {NULL, "preg_replace", "text.replacePattern(pattern, new)"},
  {NULL, "preg_match", "text.matches(pattern)"}, {NULL, "preg_match_all", "text.findAll(pattern)"}, {NULL, "substr", "text.slice(start, end)"}, {NULL, "strpos", "text.indexOf(part)"}, {NULL, "str_contains", "text.contains(part)"},
  {NULL, "str_starts_with", "text.startsWith(part)"}, {NULL, "str_ends_with", "text.endsWith(part)"}, {NULL, "str_pad", "text.padStart(length, fill)"}, {NULL, "str_repeat", "text.repeat(times)"}, {NULL, "str_split", "text.split(\"\")"},
  {NULL, "in_array", "list.contains(item)"}, {NULL, "array_push", "list.add(item)"}, {NULL, "array_map", "list.map((item) => item * 2)"}, {NULL, "array_filter", "list.filter((item) => item > 2)"}, {NULL, "array_merge", "list.addAll(items), or map.merge(other)"},
  {NULL, "array_keys", "map.keys()"}, {NULL, "array_values", "map.values()"}, {NULL, "array_key_exists", "map.has(key)"}, {NULL, "isset", "map.has(key), or value != null"}, {NULL, "array_sum", "list.sum()"}, {NULL, "array_unique", "list.unique()"},
  {NULL, "array_reverse", "list.reverse()"}, {NULL, "array_slice", "list.slice(start, end)"}, {NULL, "array_search", "list.indexOf(item)"}, {NULL, "sort", "list.sort()"}, {NULL, "usort", "list.sort((item) => item.name)"},
  {NULL, "round", "math.round(number)"}, {NULL, "floor", "math.floor(number)"}, {NULL, "ceil", "math.ceil(number)"}, {NULL, "abs", "math.abs(number)"}, {NULL, "min", "math.min(a, b), or list.min()"}, {NULL, "max", "math.max(a, b), or list.max()"},
  {NULL, "pow", "math.pow(number, power)"}, {NULL, "sqrt", "math.sqrt(number)"}, {NULL, "intdiv", "div(a, b)"}, {NULL, "number_format", "number.format(2)"}, {NULL, "intval", "int(text)"}, {NULL, "floatval", "float(text)"},
  {NULL, "parseInt", "int(text)"}, {NULL, "parseFloat", "float(text)"}, {NULL, "Number", "int(text) or decimal(text)"}, {NULL, "String", "string(value)"}, {NULL, "strval", "string(value)"}, {NULL, "is_numeric", "text.isNumber()"}, {NULL, "empty", "value.isEmpty()"}, {NULL, "array_rand", "list.random()"},
  {NULL, "rand", "random.int(1, 6)"}, {NULL, "mt_rand", "random.int(1, 6)"}, {NULL, "random_int", "random.int(1, 6)"}, {NULL, "uniqid", "random.uuid()"}, {NULL, "shuffle", "random.shuffle(list)"},
  {NULL, "date", "time.now().format(\"dd MMM yyyy\")"}, {NULL, "Date", "time.now()"}, {NULL, "now", "time.now()"}, {NULL, "strtotime", "text.toTime()"}, {NULL, "mktime", "time.of(2026, 12, 31)"}, {NULL, "microtime", "time.now()"},
  {NULL, "base64_encode", "base64.encode(text)"}, {NULL, "base64_decode", "base64.decode(text)"}, {NULL, "urlencode", "url.encode(text)"}, {NULL, "rawurlencode", "url.encode(text)"}, {NULL, "urldecode", "url.decode(text)"},
  {NULL, "encodeURIComponent", "url.encode(text)"}, {NULL, "decodeURIComponent", "url.decode(text)"}, {NULL, "json_encode", "json(value)"}, {NULL, "json_decode", "json<Settings>(text)"},
  {NULL, "md5", "hash.sha256(text)"}, {NULL, "sha1", "hash.sha256(text)"}, {NULL, "hash", "hash.sha256(text)"}, {NULL, "hash_hmac", "hash.hmac(text, key)"}, {NULL, "hash_equals", "hash.same(a, b)"}, {NULL, "error_log", "log.error(\"message\")"},
  {NULL, "str_getcsv", "csv.read(text)"}, {NULL, "fgetcsv", "csv.read(text)"}, {NULL, "fputcsv", "csv.write(rows)"}, {NULL, "var_dump", "print(value)"}, {NULL, "print_r", "print(value)"},
  {NULL, "time", "time.now()"}, {NULL, "log", "log.info(\"message\")"}, {NULL, "random", "random.int(1, 6)"}, {NULL, "slug", "text.slug()"},
};

const char *other_name_help(const char *on, const char *name) {
  for (size_t i = 0; i < sizeof others / sizeof *others; i++)
    if (!strcmp(others[i].name, name) && (on && others[i].on ? !strcmp(on, others[i].on) : on == others[i].on)) return text_format("Write: %s", others[i].help);
  return NULL;
}
