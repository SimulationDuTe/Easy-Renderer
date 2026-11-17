#pragma once

// 极简 JSON 解析器：只够读 glTF 的 JSON 部分（.gltf 文件本体，或 .glb 里的 JSON chunk）。
//
// 为什么不用现成库：这个项目一直是"能塞进 include/ 的单头文件"的风格，而 glTF 需要的
// 只是「按 key 取一个数字/数组/字符串」。为了这点需求引入一个几百 KB 的依赖不值得。
//
// 硬性要求：对畸形输入绝对不崩。所有错误都走返回值 + error 字符串，不抛异常
// （用户拖进来的模型什么样都有，解析器抛异常会把加载线程整个带走）。

#include <cstdlib>
#include <string>
#include <utility>
#include <vector>

namespace Json
{
	struct Value
	{
		enum class Type { Null, Bool, Number, String, Array, Object };

		Type type = Type::Null;
		bool boolean = false;
		double number = 0.0;
		std::string text;
		std::vector<Value> items;                            // Array 的元素
		std::vector<std::pair<std::string, Value>> members;   // Object 的键值对

		bool IsNull()   const { return type == Type::Null; }
		bool IsNumber() const { return type == Type::Number; }
		bool IsString() const { return type == Type::String; }
		bool IsArray()  const { return type == Type::Array; }
		bool IsObject() const { return type == Type::Object; }

		size_t Size() const
		{
			if (type == Type::Array)  return items.size();
			if (type == Type::Object) return members.size();
			return 0;
		}

		const Value* At(size_t index) const
		{
			if (type != Type::Array || index >= items.size()) return nullptr;
			return &items[index];
		}

		// 找不到就返回 nullptr，调用方一律当"这个字段没写"处理
		const Value* Find(const char* key) const
		{
			if (type != Type::Object || !key) return nullptr;
			for (const auto& kv : members)
				if (kv.first == key) return &kv.second;
			return nullptr;
		}

		double NumberOr(double fallback) const
		{
			return type == Type::Number ? number : fallback;
		}

		double NumberAt(const char* key, double fallback) const
		{
			const Value* v = Find(key);
			return v ? v->NumberOr(fallback) : fallback;
		}

		int IntAt(const char* key, int fallback) const
		{
			const Value* v = Find(key);
			if (!v || v->type != Type::Number) return fallback;
			return static_cast<int>(v->number);
		}

		std::string StringAt(const char* key, const std::string& fallback = std::string()) const
		{
			const Value* v = Find(key);
			return (v && v->type == Type::String) ? v->text : fallback;
		}
	};

	// 递归下降解析器。整个解析只走一遍输入，不分配中间 token。
	class Parser
	{
	public:
		// 返回 false 时 error 里是"第几个字节 + 卡在哪"，够定位问题了
		bool Parse(const char* begin, const char* end, Value& out, std::string& error)
		{
			mPos = begin;
			mEnd = end;
			mError.clear();

			SkipWhitespace();
			if (!ParseValue(out, 0))
			{
				error = mError.empty() ? "JSON 解析失败" : mError;
				return false;
			}

			SkipWhitespace();
			// 尾部多余内容不算错误：有些导出器会在末尾塞几个 \0 填充
			error.clear();
			return true;
		}

		bool Parse(const std::string& text, Value& out, std::string& error)
		{
			return Parse(text.data(), text.data() + text.size(), out, error);
		}

	private:
		static constexpr int kMaxDepth = 200;   // 防畸形输入把栈打穿

		const char* mPos = nullptr;
		const char* mEnd = nullptr;
		std::string mError;

		bool Fail(const char* reason)
		{
			if (mError.empty())
			{
				mError = reason;
				mError += "（偏移 ";
				mError += std::to_string(mPos ? (long long)(mPos - mEnd) : 0);
				mError += " 附近）";
			}
			return false;
		}

		bool Eof() const { return mPos >= mEnd; }
		char Peek() const { return (mPos < mEnd) ? *mPos : '\0'; }

		void SkipWhitespace()
		{
			while (mPos < mEnd)
			{
				const char c = *mPos;
				if (c == ' ' || c == '\t' || c == '\r' || c == '\n') ++mPos;
				else break;
			}
		}

		bool ParseValue(Value& out, int depth)
		{
			if (depth > kMaxDepth) return Fail("JSON 嵌套过深");
			if (Eof()) return Fail("JSON 意外结束");

			switch (Peek())
			{
			case '{': return ParseObject(out, depth);
			case '[': return ParseArray(out, depth);
			case '"': out.type = Value::Type::String; return ParseString(out.text);
			case 't':
				if (mEnd - mPos >= 4 && std::string(mPos, mPos + 4) == "true")
				{
					mPos += 4;
					out.type = Value::Type::Bool;
					out.boolean = true;
					return true;
				}
				return Fail("非法的字面量");
			case 'f':
				if (mEnd - mPos >= 5 && std::string(mPos, mPos + 5) == "false")
				{
					mPos += 5;
					out.type = Value::Type::Bool;
					out.boolean = false;
					return true;
				}
				return Fail("非法的字面量");
			case 'n':
				if (mEnd - mPos >= 4 && std::string(mPos, mPos + 4) == "null")
				{
					mPos += 4;
					out.type = Value::Type::Null;
					return true;
				}
				return Fail("非法的字面量");
			default: return ParseNumber(out);
			}
		}

		bool ParseNumber(Value& out)
		{
			const char* start = mPos;

			if (Peek() == '-' || Peek() == '+') ++mPos;

			bool any = false;
			while (mPos < mEnd)
			{
				const char c = *mPos;
				if ((c >= '0' && c <= '9') || c == '.' || c == 'e' || c == 'E' || c == '+' || c == '-')
				{
					++mPos;
					any = true;
				}
				else break;
			}

			if (!any) return Fail("期望一个数字");

			// 用 strtod 处理 +/- 指数和小数；这里已经保证字符集是数字类的
			const std::string token(start, mPos);
			char* endPtr = nullptr;
			const double v = std::strtod(token.c_str(), &endPtr);
			if (endPtr == token.c_str()) return Fail("数字格式错误");

			out.type = Value::Type::Number;
			out.number = v;
			return true;
		}

		bool ParseString(std::string& out)
		{
			if (Peek() != '"') return Fail("期望字符串");
			++mPos;

			out.clear();
			while (mPos < mEnd)
			{
				const char c = *mPos++;

				if (c == '"') return true;

				if (c != '\\')
				{
					out += c;
					continue;
				}

				if (Eof()) return Fail("字符串里的转义不完整");
				const char esc = *mPos++;

				switch (esc)
				{
				case '"':  out += '"';  break;
				case '\\': out += '\\'; break;
				case '/':  out += '/';  break;
				case 'b':  out += '\b'; break;
				case 'f':  out += '\f'; break;
				case 'n':  out += '\n'; break;
				case 'r':  out += '\r'; break;
				case 't':  out += '\t'; break;
				case 'u':
				{
					unsigned int cp = 0;
					if (!ParseHex4(cp)) return false;

					// 代理对：高位 D800~DBFF 后面必须跟一个 DC00~DFFF 的低位
					if (cp >= 0xD800 && cp <= 0xDBFF)
					{
						if (mEnd - mPos >= 2 && mPos[0] == '\\' && mPos[1] == 'u')
						{
							const char* save = mPos;
							mPos += 2;
							unsigned int low = 0;
							if (ParseHex4(low) && low >= 0xDC00 && low <= 0xDFFF)
								cp = 0x10000 + ((cp - 0xD800) << 10) + (low - 0xDC00);
							else
								mPos = save;   // 不是合法低位，当成单独字符处理
						}
					}

					AppendUtf8(out, cp);
					break;
				}
				default:
					return Fail("未知的转义字符");
				}
			}

			return Fail("字符串没有闭合");
		}

		bool ParseHex4(unsigned int& out)
		{
			if (mEnd - mPos < 4) return Fail("\\u 后面不足 4 位");

			unsigned int v = 0;
			for (int i = 0; i < 4; ++i)
			{
				const char c = mPos[i];
				v <<= 4;
				if (c >= '0' && c <= '9')      v |= (unsigned)(c - '0');
				else if (c >= 'a' && c <= 'f') v |= (unsigned)(c - 'a' + 10);
				else if (c >= 'A' && c <= 'F') v |= (unsigned)(c - 'A' + 10);
				else return Fail("\\u 后面不是十六进制");
			}
			mPos += 4;
			out = v;
			return true;
		}

		static void AppendUtf8(std::string& out, unsigned int cp)
		{
			if (cp < 0x80)
			{
				out += (char)cp;
			}
			else if (cp < 0x800)
			{
				out += (char)(0xC0 | (cp >> 6));
				out += (char)(0x80 | (cp & 0x3F));
			}
			else if (cp < 0x10000)
			{
				out += (char)(0xE0 | (cp >> 12));
				out += (char)(0x80 | ((cp >> 6) & 0x3F));
				out += (char)(0x80 | (cp & 0x3F));
			}
			else
			{
				out += (char)(0xF0 | (cp >> 18));
				out += (char)(0x80 | ((cp >> 12) & 0x3F));
				out += (char)(0x80 | ((cp >> 6) & 0x3F));
				out += (char)(0x80 | (cp & 0x3F));
			}
		}

		bool ParseArray(Value& out, int depth)
		{
			++mPos;   // '['
			out.type = Value::Type::Array;

			SkipWhitespace();
			if (Peek() == ']')
			{
				++mPos;
				return true;
			}

			while (true)
			{
				SkipWhitespace();
				Value item;
				if (!ParseValue(item, depth + 1)) return false;
				out.items.push_back(std::move(item));

				SkipWhitespace();
				const char c = Peek();
				if (c == ',') { ++mPos; continue; }
				if (c == ']') { ++mPos; return true; }
				return Fail("数组里期望 , 或 ]");
			}
		}

		bool ParseObject(Value& out, int depth)
		{
			++mPos;   // '{'
			out.type = Value::Type::Object;

			SkipWhitespace();
			if (Peek() == '}')
			{
				++mPos;
				return true;
			}

			while (true)
			{
				SkipWhitespace();

				std::string key;
				if (!ParseString(key)) return false;

				SkipWhitespace();
				if (Peek() != ':') return Fail("键后面期望 :");
				++mPos;

				SkipWhitespace();
				Value value;
				if (!ParseValue(value, depth + 1)) return false;
				out.members.emplace_back(std::move(key), std::move(value));

				SkipWhitespace();
				const char c = Peek();
				if (c == ',') { ++mPos; continue; }
				if (c == '}') { ++mPos; return true; }
				return Fail("对象里期望 , 或 }");
			}
		}
	};
}
