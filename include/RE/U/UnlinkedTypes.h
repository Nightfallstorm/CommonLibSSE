#pragma once

#include "RE/A/Argument.h"
#include "RE/B/BSFixedString.h"
#include "RE/B/BSTArray.h"
#include "RE/B/BSTHashMap.h"
#include "RE/I/IFunction.h"
#include "RE/L/LinkerProcessor.h"
#include "RE/P/PackedInstructionStream.h"

namespace RE {
	class LoadStorageWrapper;
}

namespace RE
{
	namespace BSScript
	{
		namespace Internal {
			struct VDescTable;
		}

		class IVMSaveLoadInterface;

		namespace ByteCode
		{
			struct InstructionDefinition
			{
			public:
				// members
				std::uint64_t unk00;        // 00
				const char*   opCodeName;   // 08 - ex: iadd
				const char*   opCodeArgs;   // 10 - ex: SII
				std::byte     majorVersion; // 18 - Papyrus major version when opCode was made
				std::byte     minorVersion; // 19 - Papyrus minor version when opCode was made
				std::uint16_t pad1A;        // 1A
				std::uint32_t pad1C;        // 1C
			};

			static_assert(sizeof(InstructionDefinition) == 0x20);
		}

		namespace UnlinkedTypes
		{
			class ConvertTypeFunctor
			{
			public:
				inline static constexpr auto RTTI = RTTI_BSScript__UnlinkedTypes__Function__ConvertTypeFunctor;
				inline static constexpr auto VTABLE = VTABLE_BSScript__UnlinkedTypes__Function__ConvertTypeFunctor;

				virtual ~ConvertTypeFunctor() = default; // 00

				virtual bool ConvertVariableType(BSFixedString* a_typeAsString, TypeInfo& a_typeOut) = 0; // 01
			};

			static_assert(sizeof(ConvertTypeFunctor) == 0x8);

			class LinkerConvertTypeFunctor : public ConvertTypeFunctor
			{
			public:
				~LinkerConvertTypeFunctor() override = default; // 00

				bool ConvertVariableType(BSFixedString* a_typeAsString, TypeInfo& a_typeOut) override; // 01 - This just jumps to LinkerProcessor::ConvertVariableType

				// members
				LinkerProcessor* linker; // 08
			};

			static_assert(sizeof(LinkerConvertTypeFunctor) == 0x10);

			class VMTypeResolveFunctor : public ConvertTypeFunctor
			{
			public:
				inline static constexpr auto RTTI = RTTI_BSScript____VMTypeResolveFunctor;
				inline static constexpr auto VTABLE = VTABLE_BSScript____VMTypeResolveFunctor;

				~VMTypeResolveFunctor() override; // 00

				bool                      ConvertVariableType(BSFixedString* a_typeAsString, TypeInfo& a_typeOut) override; // 01
				// members
				Internal::VirtualMachine* vm;                                                                               // 08
			};

			static_assert(sizeof(VMTypeResolveFunctor) == 0x10);

			struct InstructionNode
			{
				inline static constexpr std::uint32_t kArgumentsPerNode = 0x20;

				InstructionNode*    prev;     // 00 - never touched here (opcode?)
				InstructionNode*    next;     // 08
				std::uint32_t       argCount; // 10
				std::uint32_t       pad14;    // 14
				ByteCode::Argument* args;     // 18 - array, 0xC stride
			};

			class InstructionStream
			{
			public:
				class InstructionFunctor
				{
				public:
					virtual ~InstructionFunctor() = default;

					// add
					virtual bool VisitArgument(ByteCode::Argument& a_arg) = 0;                   // 01
					virtual bool VisitInstruction(std::uint32_t opCode, std::uint32_t info) = 0; // 02
				};

				struct InstructionRecord
				{
					std::uint32_t opcode; // 00 - passed whole, zero-extended, as the first Unk_02 argument (the "opcode" meaning is unconfirmed)
					std::uint32_t info;   // 04 - passed whole as the second Unk_02 argument; low 16 bits = argument count
					std::uint32_t unk08;  // 08 - not read by this walker
				};

				static_assert(sizeof(InstructionRecord) == 0xC);

				// InstructionStream::InstructionStream(unsigned int)_141280330
				explicit InstructionStream(std::uint32_t a_recordCount = 0) :
					threadScrapHeap(MemoryManager::GetSingleton()->GetThreadScrapHeap()),
					functionCodeSize(a_recordCount),
					argumentCount(0),
					localVarBitCount(0),
					memberVarBitCount(0),
					recordBuffer(a_recordCount, 8),
					records(recordBuffer.get()),
					recordWriteCursor(recordBuffer.get()),
					instructionListHead(nullptr),
					tailNode(nullptr),
					tailNextLink(&instructionListHead)
				{

				}

				// Copying isn't allowed
				InstructionStream(const InstructionStream&) = delete;

				InstructionStream& operator=(const InstructionStream&) = delete;

				// the construct-empty-then-swap sequence the game inlines in sub_141280670 and sub_1412830b0
				InstructionStream(InstructionStream&& a_rhs) noexcept :
					InstructionStream(0)
				{
					*this = std::move(a_rhs);
				}

				// swap-based: a_rhs is left holding this stream's previous contents (freed when a_rhs is destroyed)
				InstructionStream& operator=(InstructionStream&& a_rhs) noexcept
				{
					if (this != std::addressof(a_rhs)) {
						std::swap(threadScrapHeap, a_rhs.threadScrapHeap);
						std::swap(functionCodeSize, a_rhs.functionCodeSize);
						std::swap(argumentCount, a_rhs.argumentCount);
						std::swap(localVarBitCount, a_rhs.localVarBitCount);
						std::swap(memberVarBitCount, a_rhs.memberVarBitCount);
						recordBuffer.swap(a_rhs.recordBuffer);
						a_rhs.records = records;
						records = recordBuffer.get();
						a_rhs.recordWriteCursor = recordWriteCursor;
						recordWriteCursor = recordBuffer.get();
						std::swap(instructionListHead, a_rhs.instructionListHead);
						std::swap(tailNode, a_rhs.tailNode);
						std::swap(tailNextLink, a_rhs.tailNextLink);
					}
					return *this;
				}

				// sub_141280500 - releases the strings of every instruction argument, frees every node, then the record buffer
				~InstructionStream()
				{
					// original wraps the body in a TLS[0x768] = 0x17 scope, omitted
					for (auto* node = instructionListHead; node != nullptr;) {
						auto* next = node->next;
						for (std::uint32_t i = 0; i < node->argCount; ++i) {
							node->args[i].~Argument(); // BSFixedString::Release_140C28D40 for kIdentifier / kString
						}
						threadScrapHeap->Deallocate(node);
						node = next;
					}
				}

				// UnlinkedTypes::InstructionStream::sub_1412817a0 - walks the instruction stream: Unk_02 per instruction, Unk_01 per argument
				void ForEachInstruction(InstructionFunctor& a_functor) const
				{
					auto*         node = instructionListHead;
					std::uint32_t argIndex = 0;

					if (functionCodeSize == 0) {
						return;
					}

					for (std::uint32_t n = 0; n < functionCodeSize; ++n) {
						const auto record = records[n]; // 12-byte records

						if (!a_functor.VisitInstruction(record.opcode, record.info)) {
							// false ends the whole walk
							break;
						}

						bool skipArgs = false;
						for (std::uint32_t j = 0; j < static_cast<std::uint16_t>(record.info); ++j) {
							if (!skipArgs) {
								skipArgs = !a_functor.VisitArgument(node->args[argIndex]); // false only mutes the rest of this instruction
							}
							if (++argIndex >= node->argCount) {
								node = node->next;
								argIndex = 0;
							}
						}
					}
				}

				// sub_1412815d0 - unpacks a PackedInstructionStream into this stream (pass 1: bit offset -> ordinal map, pass 2: build the node list)
				void UnpackFrom(const ByteCode::PackedInstructionStream& a_packed);
				// sub_141280e80 - packs this stream into a_out (inverse of UnpackFrom) and consumes it; Pack does the work without consuming
				void Pack(ByteCode::PackedInstructionStream& a_out);
				void PackTo(ByteCode::PackedInstructionStream& a_out);
				void AddArgument(const ByteCode::Argument& a_argument);

				void ResolveVariableNames(const Internal::VDescTable& a_descTable, const BSScrapArray<BSFixedString>* a_memberVariableNames);

				// sub_141281930 - UnlinkedTypes::InstructionStream::ReadFromStorage: reads the opcodes and their arguments; mirror of the WriteInstructionsFunctor
				bool ReadFromStorage(IVMSaveLoadInterface* a_interface, LoadStorageWrapper* a_storage, std::uint8_t a_major, std::uint8_t a_minor, const char* a_relPath, ErrorLogger* a_logger);


				// members
				ScrapHeap*                                        threadScrapHeap;     // 00
				std::uint32_t                                     functionCodeSize;    // 08
				std::uint32_t                                     argumentCount;       // 0C
				std::uint32_t                                     localVarBitCount;    // 10
				std::uint32_t                                     memberVarBitCount;   // 14
				MemoryManager::AutoScrapBuffer<InstructionRecord> recordBuffer;        // 18
				InstructionRecord*                                records;             // 20
				InstructionRecord*                                recordWriteCursor;   // 28
				InstructionNode*                                  instructionListHead; // 30
				InstructionNode*                                  tailNode;            // 38
				InstructionNode**                                 tailNextLink;        // 40
			};

			static_assert(sizeof(InstructionStream) == 0x48);

			class Function
			{
			public:
				Function() :
					returnTypeName(""),
					docString(""),
					isNative(false),
					isGlobal(false),
					pad12(0),
					functionType(),
					userFlags(0),
					instructionStream(0) {}

				~Function() = default;

				// no user-written destructor: the original is the member-wise destructor inlined at every site
				// (instructionStream, localTypeArray, localNameArray, paramTypeArray, paramNameArray, docString, returnTypeName)

				Function(const Function&) = delete;

				Function& operator=(const Function&) = delete;

				Function(Function&&) noexcept = default;

				Function& operator=(Function&&) noexcept = default;

				//void Build(IFunction* a_function, BSScrapArray<BSFixedString>* a_memberVariableNames);

				// members
				BSFixedString               returnTypeName;    // 00
				BSFixedString               docString;         // 08
				bool                        isNative;          // 10
				bool                        isGlobal;          // 11
				std::uint16_t               pad12;             // 12
				IFunction::FunctionType     functionType;      // 14
				std::uint32_t               userFlags;         // 18
				BSScrapArray<BSFixedString> paramNameArray;    // 20 - index i holds the name of the parameter
				BSScrapArray<BSFixedString> paramTypeArray;    // 40 - index i holds the type of said parameter from above
				BSScrapArray<BSFixedString> localNameArray;    // 60 - index i holds the name of the local var
				BSScrapArray<BSFixedString> localTypeArray;    // 80 - index i holds the type of said local var from above
				InstructionStream           instructionStream; // A0
			};

			static_assert(sizeof(Function) == 0xE8);

			struct FunctionDebugInfo
			{
			public:
				// members
				IFunction::FunctionType     functionType;           // 00
				BSFixedString               className;              // 08
				BSFixedString               stateName;              // 10
				BSFixedString               functionName;           // 18
				BSScrapArray<std::uint16_t> instructionLineNumbers; // 20
			};

			static_assert(sizeof(FunctionDebugInfo) == 0x40);

			struct Property
			{
			public:
				// members
				std::uint32_t flags;        // 00
				std::uint32_t pad04;        // 04
				BSFixedString typeName;     // 08
				Function*     readHandler;  // 10 - get() function for the property
				Function*     writeHandler; // 18 - set() function for the property
				BSFixedString autoVarName;  // 20
				BSFixedString docString;    // 28 - Requires loadDocStrings in CompiledScriptLoader to be true
				std::uint32_t userFlags;    // 30
				std::uint32_t pad34;        // 34
			};

			static_assert(sizeof(Property) == 0x38);

			// Usage: Create an object with Create(), then pass to CompiledScriptLoader::GetClass() to fill it with information of a script class
			// See: https://en.uesp.net/wiki/Skyrim_Mod:Compiled_Script_File_Format
			// Note: This will only grab the raw unlinked data from the script, the game won't use the object when called like this
			class Object
			{
				struct VariableData
				{
				public:
					// members
					BSFixedString typeName; // 00
					std::uint64_t flags;    // 08
				};

				static_assert(sizeof(VariableData) == 0x10);

			public:
				~Object();

				static Object* Create();

				TES_HEAP_REDEFINE_NEW();

				// members
				BSFixedString                                                              fileName;              // 00
				std::uint64_t                                                              compilationTime;       // 08
				BSFixedString                                                              userName;              // 10
				BSFixedString                                                              computerName;          // 18
				std::byte                                                                  loadDebugInformation;  // 20 - is set to loadDebugInfo from CompiledScriptLoader
				std::uint64_t                                                              modificationTime;      // 28
				RE::BSScrapArray<FunctionDebugInfo*>                                       functionDebugInfoList; // 30 - requires loadDebugInfo in CompiledScriptLoader to be true
				BSTHashMap<BSFixedString, std::byte>                                       userFlagMap;           // 50
				BSFixedString                                                              className;             // 80
				BSFixedString                                                              parentClassName;       // 88
				BSFixedString                                                              docString;             // 90 - requires loadDocStrings in CompiledScriptLoader to be true
				std::uint32_t                                                              userFlags;             // 98
				std::uint32_t                                                              pad_9C;                // 9C
				BSTScrapHashMap<BSFixedString, VariableData>                               variables;             // A0
				BSTScrapHashMap<BSFixedString, Property*>                                  properties;            // D0
				BSTScrapHashMap<BSFixedString, Function*>                                  staticFunctions;       // 100
				BSTScrapHashMap<BSFixedString, Function*>                                  memberFunctions;       // 130 - Only has functions in empty state
				BSTScrapHashMap<BSFixedString, BSTScrapHashMap<BSFixedString, Function*>*> stateMap;              // 160 - Does not include the empty state functions
				std::uint32_t                                                              totalFunctions;        // 190 - staticFunctions size + memberFunctions size + all the state function variants in stateMap
				std::uint32_t                                                              pad_194;               // 194
				BSTScrapHashMap<BSFixedString, ByteCode::Argument>                         initialVariableValues; // 198
				BSFixedString                                                              autoStateName;         // 1C8 - Is blank if no auto state in script

			private:
				void Dtor();

				Object* Ctor();
			};

			static_assert(sizeof(Object) == 0x1D0);
		}
	}
}