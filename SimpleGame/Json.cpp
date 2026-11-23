#include "stdafx.h"
#include "Json.h"

#include <fstream>
#include <sstream>

bool JsonParseText(const char* text, JsonValue& out)
{
	if (text == 0)
		return false;

	JsonParser parser(text);

	return parser.Parse(out) && out.kind != JsonValue::NUL;
}

bool JsonParseFile(const char* path, JsonValue& out)
{
	std::ifstream f(path, std::ios::binary);

	if (!f)
		return false;

	std::ostringstream ss;
	ss << f.rdbuf();

	std::string text = ss.str();

	// BOM 이 붙어 있으면 건너뛴다. 카탈로그가 그렇게 저장돼 있을 수 있다.
	size_t skip = (text.size() >= 3 && (unsigned char)text[0] == 0xEF
	                                && (unsigned char)text[1] == 0xBB
	                                && (unsigned char)text[2] == 0xBF) ? 3 : 0;

	return JsonParseText(text.c_str() + skip, out);
}
