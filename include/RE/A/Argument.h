#pragma once
#include "RE/B/BSBitReader.h"
#include "RE/B/BSFixedString.h"

namespace RE {
	class LoadStorageWrapper;

	namespace BSScript {
		class IVMSaveLoadInterface;
		class WritableStringTable;
	}

	class BSStorage;
}

namespace RE::BSScript::ByteCode
{
#pragma pack(push, 4)
	struct Argument
	{
		enum class Type : std::uint32_t
		{
			kNone = 0,
			kIdentifier, // Identifier of object variables (Forms, Actors, etc.)
			kString,
			kInt,
			kFloat,
			kBool,
			kLocalVarIdx,  // index of local variable in function
			kMemberVarIdx, // index of member variable in script instance
		};

		static_assert(sizeof(Type) == 0x4);

		union Value
		{
			Value(void* a_val = nullptr);
			~Value();

			int i;
			float f;
			bool b;
			std::uint32_t idx;
			BSFixedString string;
			void* p; // Internal use only, not actual value type
		};

		static_assert(sizeof(Value) == 0x8);


		Argument();
		explicit Argument(const Type& a_type);
		Argument(const Argument& a_rhs);
		Argument(Argument&& a_rhs) noexcept;
		~Argument();

		Argument& operator=(const Argument& a_rhs);
		Argument& operator=(Argument&& a_rhs) noexcept;

		// TODO: Rest of `IsX` functions, `GetX` functions, `SetX` functions to match BSScript::Variable
		[[nodiscard]] bool IsIdentifier() const;

		[[nodiscard]] bool IsString() const;

		[[nodiscard]] Type GetType() const;

		[[nodiscard]] BSFixedString GetString() const;

		[[nodiscard]] std::int32_t GetInt() const;

		[[nodiscard]] float GetFloat() const;

		[[nodiscard]] bool GetBool() const;

		[[nodiscard]] std::uint32_t GetLocalVarIdx() const;

		[[nodiscard]] std::uint32_t GetMemberVarIdx() const;

		void SetLocalVarIdx(std::uint32_t idx);

		void SetMemberVarIdx(std::uint32_t idx);

		void SetInt(std::int32_t i);

		void SetString(const BSFixedString& string);

		void SetFloat(float f);

		void SetBool(bool b);

		// TODO: Likely identifier only for self & state?
		void SetIdentifier(const BSFixedString& identifier);

		bool ReadFromBitStream(BSBitReader& reader, std::uint32_t localVarBitCount, std::uint32_t memberVarBitCount);

		static void SkipFromBitStream(BSBitReader& reader, std::uint32_t localVarBitCount, std::uint32_t memberVarBitCount);

		// sub_141248b70 - ByteCode::Argument::ReadFromStorage: a type byte, then the value for the types that carry one; mirror of WriteArgument
		bool ReadFromStorage(LoadStorageWrapper* a_storage, IVMSaveLoadInterface* a_interface);
		// sub_141248990 - writes one instruction argument: a type byte, then the value for the types that carry one
		bool SaveToStorage(BSStorage* a_storage, WritableStringTable* a_stringTable);

	private:
		void Reset();
		void Assign(const Argument& a_rhs);

		// members
		Type type;   // 00
		Value value; // 04

	};
	static_assert(sizeof(Argument) == 0xC);

#pragma pack(pop)
}