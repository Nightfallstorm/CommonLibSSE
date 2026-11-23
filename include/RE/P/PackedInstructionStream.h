#pragma once
#include "RE/A/Argument.h"
#include "RE/B/BSBitReader.h"

namespace RE
{
	namespace BSScript
	{
		namespace ByteCode
		{
			// TODO: Move these functions to CPP
			struct PackedInstructionStream
			{
			public:
				// sub_141249060 walks a packed stream calling these; base vftable 0x141842DD8, the object is just a vptr
				class InstructionFunctor
				{
				public:
					inline static constexpr auto RTTI = RTTI_BSScript__ByteCode__PackedInstructionStream__InstructionFunctor;
					inline static constexpr auto VTABLE = VTABLE_BSScript__ByteCode__PackedInstructionStream__InstructionFunctor;

					virtual ~InstructionFunctor() = default;  // 00 - sub_141249040 is the (inlined) base destructor

					// add
					virtual bool VisitArgument(Argument& a_argument) = 0;                                                         // 01
					virtual bool VisitInstruction(std::uint32_t a_opcode, std::uint32_t a_bitOffset, std::uint32_t a_argCount) = 0;  // 02 - a_unk unused by the unpack functor, probably the instruction's start bit offset
				};
				static_assert(sizeof(InstructionFunctor) == 0x8);

				PackedInstructionStream();

				~PackedInstructionStream() { Cleanup(); }

				// the stream owns its buffer and one string reference per identifier/string operand, so it is move-only
				PackedInstructionStream(const PackedInstructionStream&) = delete;
				PackedInstructionStream& operator=(const PackedInstructionStream&) = delete;

				PackedInstructionStream(PackedInstructionStream&& a_rhs) noexcept :
					numInstructionBits(std::exchange(a_rhs.numInstructionBits, 0)),
					jumpTargetBitCount(std::exchange(a_rhs.jumpTargetBitCount, 0)),
					localVariableBitCount(std::exchange(a_rhs.localVariableBitCount, 0)),
					memberVariableBitCount(std::exchange(a_rhs.memberVariableBitCount, 0)),
					instructions(std::exchange(a_rhs.instructions, nullptr))
				{}

				// sub_141248e60 - the engine's Move hands this stream's previous contents to a temporary that is then cleaned up. Cleanup first does the same
				PackedInstructionStream& operator=(PackedInstructionStream&& a_rhs) noexcept
				{
					if (this != std::addressof(a_rhs)) {
						Cleanup();
						numInstructionBits = std::exchange(a_rhs.numInstructionBits, 0);
						jumpTargetBitCount = std::exchange(a_rhs.jumpTargetBitCount, 0);
						localVariableBitCount = std::exchange(a_rhs.localVariableBitCount, 0);
						memberVariableBitCount = std::exchange(a_rhs.memberVariableBitCount, 0);
						instructions = std::exchange(a_rhs.instructions, nullptr);
					}
					return *this;
				}

				// sub_141249640 - releases the string references the stream owns, frees the instruction buffer and clears every field
				void Cleanup();

				using VisitArgumentFn = void (*)(BSBitReader&, std::uint32_t, std::uint32_t);

				// sub_141248fa0 - maps a bit offset into the packed stream to a zero-based instruction number, 0xFFFFFFFF if it isn't an instruction boundary
				std::uint32_t GetInstructionNumberForOffset(std::uint32_t a_bitOffset) const;

				// sub_141248ed0 - PackedInstructionStream::GetBitOffsetForInstructionNumber: the bit offset of the zero-based instruction number, found by skipping instructions one at a time;
				// numInstructionBits when the stream ends first or an instruction cannot be decoded
				std::uint32_t GetBitOffsetForInstructionNumber(std::uint32_t a_instructionNumber) const
				{
					BSBitReader reader;
					reader.seek(instructions, 0);

					std::uint32_t skipped = 0;
					bool          decoded = true;
					while (reader.getBitPosition(instructions) < numInstructionBits && skipped < a_instructionNumber) {
						++skipped;
						decoded = VisitNextInstructionOperands(reader, &ByteCode::Argument::SkipFromBitStream);
						if (!decoded) {
							break;
						}
					}

					const auto position = reader.getBitPosition(instructions);
					return decoded && position < numInstructionBits ? position : numInstructionBits; // the original re-seats the reader at the end, which is the same value
				}

				bool VisitNextInstructionOperands(BSBitReader& a_reader, VisitArgumentFn a_visitArgument) const;

				void ForEachInstruction(InstructionFunctor& a_functor) const;

				// members
				std::uint32_t numInstructionBits;      // 00
				std::uint16_t jumpTargetBitCount;      // 04
				std::int8_t   localVariableBitCount;   // 06
				std::int8_t   memberVariableBitCount;  // 07
				void*         instructions;            // 08
			};
			static_assert(sizeof(PackedInstructionStream) == 0x10);
			static_assert(std::is_nothrow_move_constructible_v<PackedInstructionStream> && !std::is_copy_constructible_v<PackedInstructionStream>);
		}
	}
}
