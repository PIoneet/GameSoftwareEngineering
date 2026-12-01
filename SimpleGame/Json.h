#pragma once

#include <cstring>   // strncmp — MSVC 는 다른 헤더를 타고 들어오지만 운에 맡길 일이 아니다
#include <string>
#include <utility>
#include <vector>

// 최소 JSON.
//
// glTF 와 Resource 팩의 카탈로그가 쓰는 만큼만 읽는다. 외부 라이브러리를
// 끌어오면 과제 범위가 넘치고, 범용 파서는 이 용도에 비해 과하다.
//
// 이름은 전부 ASCII 다 (FORMAT.md 4절 — 소문자 + 언더스코어). 그래서
// \u 이스케이프를 풀 일이 없다.


struct JsonValue;

typedef std::vector<JsonValue>                        JsonArray;
typedef std::vector<std::pair<std::string, JsonValue> > JsonObject;

struct JsonValue
{
	enum Kind { NUL, BOOL, NUM, STR, ARR, OBJ };

	Kind kind = NUL;

	bool        b = false;
	double      n = 0.0;
	std::string s;

	// 값이 재귀 구조라 vector 로 들고 있는다. 깊이가 얕아(최대 6단) 괜찮다.
	JsonArray  arr;
	JsonObject obj;

	// ── 편의 접근자 ──
	const JsonValue* Find(const char* key) const
	{
		for (size_t i = 0; i < obj.size(); ++i)
			if (obj[i].first == key)
				return &obj[i].second;

		return 0;
	}

	int    Int(const char* key, int d = 0) const
	{
		const JsonValue* v = Find(key);
		return (v != 0 && v->kind == NUM) ? (int)v->n : d;
	}

	double Num(const char* key, double d = 0.0) const
	{
		const JsonValue* v = Find(key);
		return (v != 0 && v->kind == NUM) ? v->n : d;
	}

	std::string Str(const char* key) const
	{
		const JsonValue* v = Find(key);
		return (v != 0 && v->kind == STR) ? v->s : std::string();
	}

	const JsonValue* Arr(const char* key) const
	{
		const JsonValue* v = Find(key);
		return (v != 0 && v->kind == ARR) ? v : 0;
	}
};

class JsonParser
{
public:
	JsonParser(const char* p) : m_P(p) {}

	bool Parse(JsonValue& out)
	{
		Skip();

		if (!Value(out))
			return false;

		return true;
	}

private:
	const char* m_P;

	void Skip()
	{
		while (*m_P == ' ' || *m_P == '\t' || *m_P == '\n' || *m_P == '\r')
			++m_P;
	}

	bool Value(JsonValue& v)
	{
		Skip();

		switch (*m_P)
		{
		case '{':  return Object(v);
		case '[':  return Array(v);
		case '"':  v.kind = JsonValue::STR;  return String(v.s);

		case 't':
			if (strncmp(m_P, "true", 4) != 0) return false;
			m_P += 4;  v.kind = JsonValue::BOOL;  v.b = true;
			return true;

		case 'f':
			if (strncmp(m_P, "false", 5) != 0) return false;
			m_P += 5;  v.kind = JsonValue::BOOL;  v.b = false;
			return true;

		case 'n':
			if (strncmp(m_P, "null", 4) != 0) return false;
			m_P += 4;  v.kind = JsonValue::NUL;
			return true;

		default:   return Number(v);
		}
	}

	bool String(std::string& out)
	{
		if (*m_P != '"')
			return false;

		++m_P;

		while (*m_P != '"')
		{
			if (*m_P == '\0')
				return false;

			if (*m_P == '\\')
			{
				++m_P;

				switch (*m_P)
				{
				case 'n':  out += '\n';  break;
				case 't':  out += '\t';  break;
				case 'r':  out += '\r';  break;
				case 'b':  out += '\b';  break;
				case 'f':  out += '\f';  break;

				// \u 는 이 파일들에 나오지 않는다. 나오면 네 자리를 건너뛰고
				// '?' 로 둔다 — 이름을 못 찾을 뿐 파싱은 이어진다.
				case 'u':  out += '?';  m_P += 4;  break;

				default:   out += *m_P;  break;
				}

				++m_P;

				continue;
			}

			out += *m_P++;
		}

		++m_P;

		return true;
	}

	bool Number(JsonValue& v)
	{
		char* end = 0;

		v.n    = strtod(m_P, &end);
		v.kind = JsonValue::NUM;

		if (end == m_P)
			return false;

		m_P = end;

		return true;
	}

	bool Array(JsonValue& v)
	{
		v.kind = JsonValue::ARR;

		++m_P;   // '['
		Skip();

		if (*m_P == ']') { ++m_P; return true; }

		for (;;)
		{
			v.arr.push_back(JsonValue());

			if (!Value(v.arr.back()))
				return false;

			Skip();

			if (*m_P == ',') { ++m_P; continue; }
			if (*m_P == ']') { ++m_P; return true; }

			return false;
		}
	}

	bool Object(JsonValue& v)
	{
		v.kind = JsonValue::OBJ;

		++m_P;   // '{'
		Skip();

		if (*m_P == '}') { ++m_P; return true; }

		for (;;)
		{
			Skip();

			std::string key;

			if (!String(key))
				return false;

			Skip();

			if (*m_P != ':')
				return false;

			++m_P;

			v.obj.push_back(std::make_pair(key, JsonValue()));

			if (!Value(v.obj.back().second))
				return false;

			Skip();

			if (*m_P == ',') { ++m_P; continue; }
			if (*m_P == '}') { ++m_P; return true; }

			return false;
		}
	}
};

// 문자열 하나를 통째로 읽는다. 실패하면 false.
bool JsonParseText(const char* text, JsonValue& out);

// 파일을 읽어 파싱한다. UTF-8 BOM 은 건너뛴다.
bool JsonParseFile(const char* path, JsonValue& out);
