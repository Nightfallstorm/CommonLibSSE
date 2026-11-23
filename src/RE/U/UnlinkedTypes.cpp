#include "RE/U/UnlinkedTypes.h"

#include "RE/B/BSStorage.h"
#include "RE/C/CodeTasklet.h"
#include "RE/E/ErrorLogger.h"
#include "RE/I/IVMSaveLoadInterface.h"
#include "RE/M/MemoryManager.h"
#include "RE/S/ScriptFunction.h"
#include "RE/V/VDescTable.h"

namespace
{
	// UnlinkedTypes::(anon)::BuildInstructionOffsetMapFunctor - vtable 0x14184AF88
	class BuildInstructionOffsetMapFunctor : public RE::BSScript::ByteCode::PackedInstructionStream::InstructionFunctor
	{
	public:
		using OffsetToOrdinalMap = RE::BSTScrapHashMap<std::uint32_t, std::uint32_t>; // instruction start bit offset -> zero-based instruction ordinal

		BuildInstructionOffsetMapFunctor() :
			instructionCount(0),
			pad0C(0) {} // sub_1412858F0 is the map constructor

		BuildInstructionOffsetMapFunctor(const BuildInstructionOffsetMapFunctor&) = delete;

		BuildInstructionOffsetMapFunctor& operator=(const BuildInstructionOffsetMapFunctor&) = delete;

		~BuildInstructionOffsetMapFunctor() override = default; // 00 - base dtor sub_141249040, map destroyed implicitly (sub_141285B60)

		// Func1_141285240 - always returns false, the operands are irrelevant here
		bool VisitArgument([[maybe_unused]] RE::BSScript::ByteCode::Argument& a_argument) override
		{
			return false;
		}

		// Func2_141285190 - map[bitOffset] = ordinal, an existing key is not overwritten
		bool VisitInstruction(std::uint32_t, std::uint32_t a_bitOffset, std::uint32_t) override
		{
			offsetToOrdinal.emplace(a_bitOffset, instructionCount);
			++instructionCount;
			return true;
		}

		// members
		std::uint32_t      instructionCount; // 08 - the ordinal handed to the next instruction
		std::uint32_t      pad0C;            // 0C
		OffsetToOrdinalMap offsetToOrdinal;  // 10
	};

	static_assert(sizeof(BuildInstructionOffsetMapFunctor) == 0x40);

	struct PendingInstruction
	{
	public:
		PendingInstruction(RE::BSScript::UnlinkedTypes::InstructionStream& a_stream, std::uint32_t a_opcode) :
			stream(std::addressof(a_stream)),
			opcode(a_opcode),
			rewritePropertyCalls(false),
			argCount(0),
			recordSlot(a_stream.recordWriteCursor++), // takes the current slot, then advances by sizeof(InstructionRecord) = 0xC
			valid(true) {}

		// sub_141282290 - ~PendingInstruction
		~PendingInstruction()
		{
			using OpCode = RE::BSScript::Internal::CodeTasklet::OpCode;

			if (valid && rewritePropertyCalls) {
				rewritePropertyCalls = false;

				const RE::BSFixedString name = arguments[0].GetString(); // GetStringLiteral_141247F60
				const std::string_view  text = name.c_str();
				if (text.size() >= 6 && text.starts_with("::")) {
					const auto suffix = text.size() - 4;
					if (_stricmp(text.data() + suffix, "_get") == 0) {
						opcode = static_cast<std::uint32_t>(OpCode::kPROPGET);
					} else if (_stricmp(text.data() + suffix, "_set") == 0) {
						opcode = static_cast<std::uint32_t>(OpCode::kPROPSET);
					}

					if (opcode != static_cast<std::uint32_t>(OpCode::kCALLMETHOD)) {
						DiscardArguments(); // retract the arguments already appended to the stream
						auto stringArg = RE::BSScript::ByteCode::Argument();
						stringArg.SetString(RE::BSFixedString(std::string(text.substr(2, suffix - 2)).c_str()));
						AddArgument(stringArg);
						AddArgument(arguments[1]);
						AddArgument(opcode == static_cast<std::uint32_t>(OpCode::kPROPGET) ? arguments[2] : arguments[3]);
					}
				}
			}

			if (!valid) {
				opcode = 0;
				DiscardArguments();
			}

			recordSlot->opcode = opcode;
			recordSlot->info = static_cast<std::uint16_t>(argCount); // BN shows a word store, see the note on the store width
			// ~arguments (sub_141285ac0) runs as the member destructor
		}

		// sub_141282480 - appends the argument to the target stream, counts it, and keeps a copy while the property rewrite is enabled
		void AddArgument(const RE::BSScript::ByteCode::Argument& a_argument)
		{
			stream->AddArgument(a_argument);
			++argCount;
			if (rewritePropertyCalls) {
				arguments.push_back(a_argument); // sub_141286070
			}
		}

		// sub_1412824c0 - retracts the last argCount arguments this instruction appended to the stream, freeing nodes that become empty
		void DiscardArguments()
		{
			auto* tail = stream->tailNode;
			if (!tail) {
				return;
			}

			stream->argumentCount -= argCount;

			RE::BSScript::UnlinkedTypes::InstructionNode* emptied = nullptr;
			while (argCount != 0) {
				if (emptied) {
					tail = emptied->prev;
					tail->next = nullptr;
					stream->tailNextLink = &tail->next;
					stream->threadScrapHeap->Deallocate(emptied);
					stream->tailNode = tail;
				}

				auto       take = argCount;
				const auto nodeCount = tail->argCount;
				if (take >= nodeCount) {
					emptied = tail;
					take = nodeCount;
				}

				tail->argCount = nodeCount - take;
				argCount -= take;
				for (std::uint32_t i = 0; i < take; ++i) {
					tail->args[nodeCount - 1 - i].~Argument(); // releases the string for kIdentifier / kString
				}
			}
		}

		// sub_1412824c0 - PendingInstruction::DiscardArguments: takes back the arguments this instruction added to the stream; they are always the last ones of the node list
		void DiscardPendingArguments()
		{
			auto* node = stream->tailNode;
			if (!node) {
				return;
			}

			stream->argumentCount -= argCount;

			RE::BSScript::UnlinkedTypes::InstructionNode* emptied = nullptr; // a node that gave all its arguments back; unlinked at the start of the next round
			while (argCount != 0) {
				if (emptied) {
					node = emptied->prev;
					node->next = nullptr;
					stream->tailNextLink = &node->next;
					stream->threadScrapHeap->Deallocate(emptied);
					stream->tailNode = node;
					emptied = nullptr; // the original leaves it set, but it is always overwritten before it could be used again
				}

				const std::uint32_t nodeCount = node->argCount;
				std::uint32_t       take = argCount;
				if (take >= nodeCount) {
					emptied = node;
					take = nodeCount;
				}
				node->argCount = nodeCount - take;
				argCount -= take;

				for (std::uint32_t i = 0; i < take; ++i) {
					node->args[nodeCount - 1 - i].~Argument(); // BSFixedString::Release for identifier and string arguments
				}
			}
		}

		// sub_141282290 - finishes the instruction: rewrites legacy property calls, drops the arguments of a broken instruction and writes its record
		// DIVERGENCE: Does not rewrite legacy calls
		void Finish()
		{
			if (!valid) {
				opcode = 0;
				DiscardPendingArguments();
			}

			recordSlot->opcode = opcode;
			recordSlot->info = static_cast<std::uint16_t>(argCount); // low 16 bits = the argument count; sub_141285ac0 then destroys the array (PendingInstruction's destructor here)
		}

		// members
		RE::BSScript::UnlinkedTypes::InstructionStream*                    stream;               // 00
		std::uint32_t                                                      opcode;               // 08
		bool                                                               rewritePropertyCalls; // 0C - 0 for the unpack functor; nonzero also makes VisitArgument keep a copy in `arguments` and enables the rewrite in the destructor
		std::uint32_t                                                      argCount;             // 10 - the low 16 bits are stored into the record
		std::uint32_t                                                      pad14;                // 14
		RE::BSScript::UnlinkedTypes::InstructionStream::InstructionRecord* recordSlot;           // 18
		bool                                                               valid;                // 20 - 1 at creation; 0 turns the instruction into a nop
		std::uint8_t                                                       pad21[7];             // 21
		RE::BSTArray<RE::BSScript::ByteCode::Argument>                     arguments;            // 28
	};

	static_assert(sizeof(PendingInstruction) == 0x40);

	// TODO: This is used in other places
	// UnlinkedTypes::(anon)::UnpackInstructionsFunctor - vtable 0x14184AFA8
	class UnpackInstructionsFunctor : public RE::BSScript::ByteCode::PackedInstructionStream::InstructionFunctor
	{
	public:
		using OffsetToOrdinalMap = RE::BSTScrapHashMap<std::uint32_t, std::uint32_t>; // bit offset -> instruction ordinal, entries {key, value, next}

		UnpackInstructionsFunctor(RE::BSScript::UnlinkedTypes::InstructionStream* a_target, OffsetToOrdinalMap& a_offsetToOrdinal) :
			target(a_target),
			offsetToOrdinal(std::addressof(a_offsetToOrdinal)),
			fallbackOrdinal(a_target->functionCodeSize),
			pad1C(0),
			heap(RE::MemoryManager::GetSingleton()->GetThreadScrapHeap()),
			current(nullptr),
			instructionCount(0),
			currentOpcode(0),
			currentArgIndex(0),
			currentArgCount(0) {}

		UnpackInstructionsFunctor(const UnpackInstructionsFunctor&) = delete;

		UnpackInstructionsFunctor& operator=(const UnpackInstructionsFunctor&) = delete;

		// commits the last pending instruction (the driver's inlined cleanup)
		~UnpackInstructionsFunctor() override
		{
			if (heap && current) {
				std::destroy_at(current); // sub_141282290
				heap->Deallocate(current);
				current = nullptr;
			}
		}

		// Func1_1412853A0 - appends the operand; the last operand of jmp/jmpt/jmpf is converted from an absolute bit offset to a relative instruction offset
		bool VisitArgument(RE::BSScript::ByteCode::Argument& a_argument) override
		{
			using OpCode = RE::BSScript::Internal::CodeTasklet::OpCode;

			if (current) {
				const bool isJump = currentOpcode >= static_cast<std::uint32_t>(OpCode::kJMP) && currentOpcode <= static_cast<std::uint32_t>(OpCode::kJMPF);
				if (!isJump || currentArgIndex != currentArgCount - 1) {
					current->AddArgument(a_argument);
				} else {
					const auto          bitOffset = static_cast<std::uint32_t>(a_argument.GetInt()); // GetIntLiteral_141247FA0
					const auto          found = offsetToOrdinal->find(bitOffset);
					const std::uint32_t ordinal = found != offsetToOrdinal->end() ? found->second : fallbackOrdinal;

					// instructionCount was already incremented for the jump itself, so this is the signed distance from the jump to its target
					RE::BSScript::ByteCode::Argument relative;
					relative.SetInt(static_cast<std::int32_t>(ordinal - instructionCount + 1));
					current->AddArgument(relative);
				}
			}

			++currentArgIndex;
			return true;
		}

		// sub_141285190's sibling, Func2_1412852B0 - closes the previous pending instruction and starts a new one
		bool VisitInstruction(std::uint32_t a_opcode, std::uint32_t, std::uint32_t a_argCount) override
		{
			if (heap) {
				if (current) {
					std::destroy_at(current); // sub_141282290 - commits the previous record
					heap->Deallocate(current);
				}

				current = static_cast<PendingInstruction*>(heap->Allocate(sizeof(PendingInstruction), 8));
				if (current) {
					std::construct_at(current, *target, a_opcode);
				}
			}

			++instructionCount;
			currentOpcode = a_opcode;
			currentArgIndex = 0;
			currentArgCount = a_argCount;
			return true;
		}

		// members
		RE::BSScript::UnlinkedTypes::InstructionStream* target;           // 08
		OffsetToOrdinalMap*                             offsetToOrdinal;  // 10 - owned by the caller
		std::uint32_t                                   fallbackOrdinal;  // 18 - target->functionCodeSize, used when a jump target isn't in the map (jump to the end)
		std::uint32_t                                   pad1C;            // 1C
		RE::ScrapHeap*                                  heap;             // 20 - thread scrap heap, allocates/frees the pending instruction
		PendingInstruction*                             current;          // 28 - null until the first VisitInstruction
		std::uint32_t                                   instructionCount; // 30 - incremented per VisitInstruction, after the pending node is built
		std::uint32_t                                   currentOpcode;    // 34
		std::uint32_t                                   currentArgIndex;  // 38 - incremented per VisitArgument
		std::uint32_t                                   currentArgCount;  // 3C - argCount of the instruction being visited
	};

	static_assert(sizeof(UnpackInstructionsFunctor) == 0x40);

	using RE::BSScript::ByteCode::Argument;
	using OpCode = RE::BSScript::Internal::CodeTasklet::OpCode;

	[[nodiscard]] bool IsJumpOpcode(std::uint32_t a_opcode)
	{
		return a_opcode >= static_cast<std::uint32_t>(OpCode::kJMP) && a_opcode <= static_cast<std::uint32_t>(OpCode::kJMPF);
	}

	[[nodiscard]] std::uint32_t CallCountBias(std::uint32_t a_opcode)
	{
		switch (static_cast<OpCode>(a_opcode)) {
		case OpCode::kCALLMETHOD:
		case OpCode::kCALLSTATIC:
			return 3;
		case OpCode::kCALLPARENT:
			return 2;
		default:
			return 0;
		}
	}

	[[nodiscard]] std::uint32_t ZigZag(std::int32_t a_value)
	{
		return (static_cast<std::uint32_t>(a_value) << 1) ^ static_cast<std::uint32_t>(a_value >> 31);
	}

	// total bits of one operand: 3-bit type tag plus the payload ReadFromBitStream expects
	[[nodiscard]] std::uint32_t ArgumentBits(const Argument& a_arg, std::uint32_t a_localBits, std::uint32_t a_memberBits)
	{
		using Type = Argument::Type;
		switch (a_arg.GetType()) {
		case Type::kIdentifier:
		case Type::kString:
			return 3 + 62;
		case Type::kInt:
		{
			const auto encoded = ZigZag(a_arg.GetInt());
			return 3 + (encoded < 0x20 ? 6u : encoded < 0x2000 ? 15u : 34u);
		}
		case Type::kFloat:
			return 3 + 32;
		case Type::kBool:
			return 3 + 1;
		case Type::kLocalVarIdx:
			return 3 + a_localBits;
		case Type::kMemberVarIdx:
			return 3 + a_memberBits;
		default:
			return 3;
		}
	}

	// the inverse of BSBitReader: little endian, bits fill every 64-bit word from the low end
	class PackedBitWriter
	{
	public:
		explicit PackedBitWriter(std::uint64_t* a_words) :
			words(a_words) {}

		[[nodiscard]] std::uint32_t Position() const { return static_cast<std::uint32_t>(position); }

		void Write(std::uint64_t a_value, std::uint32_t a_count) // a_count < 64
		{
			WriteAt(position, a_value, a_count);
			position += a_count;
		}

		void WriteAt(std::uint64_t a_position, std::uint64_t a_value, std::uint32_t a_count)
		{
			const std::uint64_t mask = (std::uint64_t{ 1 } << a_count) - 1;
			const std::uint64_t value = a_value & mask;
			const auto          word = a_position >> 6;
			const auto          shift = static_cast<std::uint32_t>(a_position & 63);

			words[word] = (words[word] & ~(mask << shift)) | (value << shift);
			if (shift + a_count > 64) {
				const auto spill = 64 - shift;
				words[word + 1] = (words[word + 1] & ~(mask >> spill)) | (value >> spill);
			}
		}

		// sub_141248400 (derived from Argument::ReadFromBitStream)
		void WriteArgument(const Argument& a_arg, std::uint32_t a_localBits, std::uint32_t a_memberBits)
		{
			using Type = Argument::Type;
			Write(static_cast<std::uint64_t>(a_arg.GetType()), 3);
			switch (a_arg.GetType()) {
			case Type::kIdentifier:
			case Type::kString:
			{
				// the packed stream owns one reference per string operand (the unlinked argument's own reference is released
				// when the source stream is destroyed); ~ScriptFunction is meant to release it again
				alignas(RE::BSFixedString) std::byte keepAlive[sizeof(RE::BSFixedString)];
				new(keepAlive) RE::BSFixedString(a_arg.GetString()); // acquires, intentionally never destroyed
				Write(reinterpret_cast<std::uintptr_t>(a_arg.GetString().raw()) >> 2, 62);
				break;
			}
			case Type::kInt:
			{
				const auto encoded = ZigZag(a_arg.GetInt());
				if (encoded < 0x20) {
					Write(encoded | 0x20, 6);
				} else if (encoded < 0x2000) {
					Write(encoded & 0x1F, 6);
					Write(((encoded >> 5) & 0xFF) | 0x100, 9);
				} else {
					Write(encoded & 0x1F, 6);
					Write((encoded >> 5) & 0xFF, 9);
					Write(encoded >> 13, 19);
				}
				break;
			}
			case Type::kFloat:
				Write(std::bit_cast<std::uint32_t>(a_arg.GetFloat()), 32);
				break;
			case Type::kBool:
				Write(a_arg.GetBool() ? 1 : 0, 1);
				break;
			case Type::kLocalVarIdx:
				Write(a_arg.GetLocalVarIdx(), a_localBits);
				break;
			case Type::kMemberVarIdx:
				Write(a_arg.GetMemberVarIdx(), a_memberBits);
				break;
			default:
				break;
			}
		}

	private:
		std::uint64_t* words;
		std::uint64_t  position{ 0 };
	};

	// UnlinkedTypes::(anon)::CountInstructionInfo (vtable 0x14184AF48) - behaviour derived from the writer, its virtuals are unseen
	class CountInstructionInfo final : public RE::BSScript::UnlinkedTypes::InstructionStream::InstructionFunctor
	{
	public:
		CountInstructionInfo(std::uint32_t a_localBits, std::uint32_t a_memberBits) :
			localBits(a_localBits), memberBits(a_memberBits) {}

		bool VisitInstruction(std::uint32_t a_opcode, std::uint32_t a_info) override
		{
			opcode = a_opcode;
			argCount = static_cast<std::uint16_t>(a_info);
			argIndex = 0;
			fixedBits += 6 + (CallCountBias(a_opcode) != 0 ? 9 : 0);
			return true;
		}

		bool VisitArgument(Argument& a_arg) override
		{
			if (IsJumpOpcode(opcode) && argIndex == argCount - 1) {
				++jumpCount; // written untagged in jumpBits, added once the width is known
			} else {
				fixedBits += ArgumentBits(a_arg, localBits, memberBits);
			}
			++argIndex;
			return true;
		}

		std::uint32_t fixedBits{ 0 };
		std::uint32_t jumpCount{ 0 };

	private:
		std::uint32_t localBits;
		std::uint32_t memberBits;
		std::uint32_t opcode{ 0 };
		std::uint32_t argCount{ 0 };
		std::uint32_t argIndex{ 0 };
	};
}

namespace RE
{
	namespace BSScript
	{
		namespace UnlinkedTypes
		{
			Object::~Object()
			{
				Dtor();
			}

			void Object::Dtor()
			{
				using func_t = decltype(&Object::Dtor);
				static REL::Relocation<func_t> func{ RELOCATION_ID(98654, 105309) };
				return func(this);
			}

			Object* Object::Ctor()
			{
				using func_t = decltype(&Object::Ctor);
				static REL::Relocation<func_t> func{ RELOCATION_ID(98759, 105410) };
				return func(this);
			}

			Object* Object::Create()
			{
				auto object = malloc<Object>();
#ifdef __clang__
#	pragma clang diagnostic push
#	pragma clang diagnostic ignored "-Wnontrivial-memaccess"
#endif
				std::memset(object, 0, sizeof(Object));
#ifdef __clang__
#	pragma clang diagnostic pop
#endif
				if (object) {
					object->Ctor();
				}
				return object;
			}

			// sub_1412815d0 - unpacks a PackedInstructionStream into this stream
			void InstructionStream::UnpackFrom(const ByteCode::PackedInstructionStream& a_packed)
			{
				// pass 1: instruction start bit offset -> zero-based instruction ordinal
				BuildInstructionOffsetMapFunctor buildMap;
				a_packed.ForEachInstruction(buildMap); // sub_141249060

				// pass 2: build the node list, jump targets are converted from absolute bit offsets to relative instruction offsets
				UnpackInstructionsFunctor unpack(this, buildMap.offsetToOrdinal);
				a_packed.ForEachInstruction(unpack);

				localVarBitCount = a_packed.localVariableBitCount;
				memberVarBitCount = a_packed.memberVariableBitCount;
				// ~UnpackInstructionsFunctor commits and frees the last pending instruction, ~BuildInstructionOffsetMapFunctor destroys the map
			}

			// sub_141282110 - appends an argument copy to the node list, chaining a new 0x20-argument node when the tail is full
			void InstructionStream::AddArgument(const ByteCode::Argument& a_argument)
			{
				// original wraps the body in a TLS[0x768] = 0x17 scope, omitted
				if (!tailNode || tailNode->argCount == InstructionNode::kArgumentsPerNode) {
					auto* node = static_cast<InstructionNode*>(threadScrapHeap->Allocate(sizeof(InstructionNode) + InstructionNode::kArgumentsPerNode * sizeof(ByteCode::Argument), 8)); // 0x1A0
					node->argCount = 0;
					node->args = reinterpret_cast<ByteCode::Argument*>(node + 1); // inline storage right after the 0x20-byte header
					node->next = nullptr;
					node->prev = tailNode;
					*tailNextLink = node;
					tailNextLink = &node->next;
					tailNode = node;
				}

				if (!instructionListHead) {
					instructionListHead = tailNode;
				}

				auto* slot = tailNode->args + tailNode->argCount;
				++tailNode->argCount;
				if (slot) {
					std::construct_at(slot, a_argument); // Argument copy constructor, 0x1285970
				}
				++argumentCount;
			}

			void InstructionStream::ResolveVariableNames(const Internal::VDescTable& a_descTable, const BSScrapArray<BSFixedString>* a_memberVariableNames)
			{
				using Type = ByteCode::Argument::Type;

				for (auto* node = instructionListHead; node != nullptr; node = node->next) {
					for (std::uint32_t i = 0; i < node->argCount; ++i) {
						auto& argument = node->args[i];

						if (argument.GetType() == Type::kMemberVarIdx && a_memberVariableNames) {
							const auto index = argument.GetMemberVarIdx();
							bool       resolved = false;

							if (index == 0) {
								argument.SetIdentifier("self"); // data_1431D0C20
								resolved = true;
							} else if (index == 1) {
								argument.SetIdentifier("::State"); // data_1431D0C18
								resolved = true;
							} else if (index - 2 < a_memberVariableNames->size()) {
								const BSFixedString name = (*a_memberVariableNames)[index - 2];
								if (!name.empty()) {
									// the original compares against the interned empty string
									argument.SetIdentifier(name);
									resolved = true;
								}
							}

							if (!resolved) {}
						} else if (argument.GetType() == Type::kLocalVarIdx) {
							const auto index = argument.GetLocalVarIdx();
							if (index >= a_descTable.totalEntries) {} else {
								argument.SetIdentifier(a_descTable.entries[index].first);
							}
						}
					}
				}
			}

			// sub_141280e80 (the packing half) - the stream is left untouched except for records[i].unk08, which receives each instruction's bit offset
			void InstructionStream::Pack(ByteCode::PackedInstructionStream& a_out)
			{
				// original wraps the body in a TLS[0x768] = 0x17 scope, omitted

				// pass 1: size. The jump target width n is the smallest n with 2^n > fixedBits + n * jumpCount
				CountInstructionInfo counter(localVarBitCount, memberVarBitCount);
				ForEachInstruction(counter);

				std::uint32_t jumpBits = 1;
				while ((std::uint64_t{ 1 } << jumpBits) <= std::uint64_t{ counter.fixedBits } + std::uint64_t{ jumpBits } * counter.jumpCount) {
					++jumpBits;
				}
				const std::uint32_t totalBits = counter.fixedBits + jumpBits * counter.jumpCount;

				// whole qwords: the writer and BSBitReader both access 64-bit words (the original rounds to 4 bytes)
				std::uint64_t* words = nullptr;
				if (totalBits != 0) {
					const std::size_t byteCount = ((static_cast<std::size_t>(totalBits) + 63) / 64) * 8;
					words = static_cast<std::uint64_t*>(RE::malloc(byteCount));
					std::memset(words, 0, byteCount);
				}

				// pass 2: write
				struct Fixup
				{
					std::uint32_t bitPosition;
					std::uint32_t targetIndex;
				};
				std::vector<Fixup> fixups;
				fixups.reserve(counter.jumpCount);

				PackedBitWriter     writer(words);
				const std::uint64_t jumpMask = (std::uint64_t{ 1 } << jumpBits) - 1;

				auto*         node = instructionListHead;
				std::uint32_t argIndex = 0;
				for (std::uint32_t i = 0; i < functionCodeSize; ++i) {
					auto&      record = records[i];
					const auto opcode = record.opcode;
					const auto argCount = static_cast<std::uint16_t>(record.info);

					record.unk08 = writer.Position();
					writer.Write(opcode & 0x3F, 6);
					if (const auto bias = CallCountBias(opcode); bias != 0) {
						writer.Write((argCount - bias) & 0x1FF, 9);
					}

					for (std::uint32_t k = 0; k < argCount; ++k) {
						const auto& arg = node->args[argIndex];
						if (IsJumpOpcode(opcode) && k == argCount - 1) {
							const std::int32_t  relative = arg.GetType() == Argument::Type::kInt ? arg.GetInt() : 0; // GetIntLiteral leaves 0 for a non-int
							const std::uint32_t target = static_cast<std::uint32_t>(relative + static_cast<std::int32_t>(i)) & jumpMask;
							fixups.push_back(Fixup{ .bitPosition = writer.Position(), .targetIndex = target });
							writer.Write(target, jumpBits);
						} else {
							writer.WriteArgument(arg, localVarBitCount, memberVarBitCount);
						}

						if (++argIndex >= node->argCount) {
							node = node->next;
							argIndex = 0;
						}
					}
				}
				assert(writer.Position() == totalBits);

				// pass 3: instruction index -> bit offset (past-the-end = totalBits)
				for (const auto& fixup : fixups) {
					const std::uint32_t bitOffset = fixup.targetIndex < functionCodeSize ? records[fixup.targetIndex].unk08 : totalBits;
					writer.WriteAt(fixup.bitPosition, bitOffset, jumpBits);
				}

				a_out.Cleanup();
				a_out.numInstructionBits = totalBits;
				a_out.jumpTargetBitCount = static_cast<std::uint16_t>(jumpBits);
				a_out.localVariableBitCount = static_cast<std::int8_t>(localVarBitCount);
				a_out.memberVariableBitCount = static_cast<std::int8_t>(memberVarBitCount);
				a_out.instructions = words;
			}

			// sub_141280e80
			void InstructionStream::PackTo(ByteCode::PackedInstructionStream& a_out)
			{
				Pack(a_out);
				// sub_141280670: the stream is consumed. Its destructor releases the string arguments and frees the nodes
				// that the original frees one by one while it writes
				*this = InstructionStream(0);
			}

			/*void Function::Build(IFunction* a_function, BSScrapArray<BSFixedString>* a_memberVariableNames)
			{
				// Reset unlinked function
				*this = {};

				auto* function = a_function;
				if (!function) {
					return;
				}

				// original wraps the string stores in a TLS[0x768] = 0x17 scope (allocation category?), omitted
				returnTypeName = function->GetReturnType().TypeAsString();
				docString = function->GetDocString();
				isNative = function->GetIsNative();
				isGlobal = function->GetIsStatic();
				functionType = function->GetFunctionType();
				userFlags = function->GetUserFlags();

				paramNameArray.resize(function->GetParamCount());
				paramTypeArray.resize(function->GetParamCount());
				for (std::uint32_t i = 0; i < paramNameArray.size(); ++i) {
					BSFixedString name("");
					TypeInfo      type;
					function->GetParam(i, name, type);

					paramNameArray[i] = name;
					paramTypeArray[i] = type.TypeAsString();
				}

				if (isNative) {
					localNameArray.clear();
					localTypeArray.clear();
					return;
				}

				auto* scriptFunction = static_cast<Internal::ScriptFunction*>(function); // the HLIL reads ScriptFunction fields directly
				auto& descTable = scriptFunction->descTable;

				localNameArray.resize(descTable.totalEntries - descTable.paramCount);
				localTypeArray.resize(descTable.totalEntries - descTable.paramCount);
				for (std::uint32_t i = 0; i < localNameArray.size(); ++i) {
					const std::uint32_t index = descTable.paramCount + i;
					// original: index >= totalEntries -> EmptyDescTableEntry_141247c50 (unreachable here)
					const auto&         entry = descTable.entries[index];
					localNameArray[i] = entry.first;
					localTypeArray[i] = entry.second.TypeAsString();
				}

				const auto instructionCount = scriptFunction->instructions.GetInstructionNumberForOffset(scriptFunction->instructions.numInstructionBits);

				InstructionStream stream(instructionCount);                    // InstructionStream::InstructionStream(unsigned int)_141280330
				stream.UnpackFrom(scriptFunction->instructions);               // CALL(0x12815D0, void, UnlinkedTypes::InstructionStream*, RE::BSScript::ByteCode::PackedInstructionStream*)(&stream, &scriptFunction->instructions);  // sub_1412815d0
				stream.ResolveVariableNames(descTable, a_memberVariableNames); // CALL(0x1280B70, void, UnlinkedTypes::InstructionStream*, Internal::VDescTable*, BSScrapArray<BSFixedString>*, ErrorLogger*, const BSFixedString*, const BSFixedString*)(&stream, &descTable, a_memberVariableNames, a_logger, &function->GetObjectTypeName(), &function->GetName());  // sub_141280b70 - the decompile

				instructionStream = std::move(stream);
				// stream now holds the output's previous contents (empty after the reset) and is destroyed here, ~InstructionStream_141280500
			}*/
		}
	}
}