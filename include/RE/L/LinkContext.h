#pragma once

#include "RE/B/BSFixedString.h"
#include "RE/B/BSTHashMap.h"
#include "RE/B/BSTSmartPointer.h"
#include "RE/I/IFunction.h"
#include "RE/O/ObjectTypeInfo.h"
#include "RE/P/PropertyTypeInfo.h"
#include "RE/T/TypeInfo.h"
#include "RE/V/Variable.h"

namespace RE
{
	namespace BSScript
	{
		class LinkContext
		{
		public:
			/*
			 *+0x000    int64_t BSScript::Internal::LinkedType::dtor_141287580(struct BSScript::Internal::LinkedType* this)

+0x00a        int64_t var_28 = -2
+0x02c        byte* _entries = this->stateMap._entries
+0x02c
+0x033        if (_entries == 0)
+0x082            this->stateMap._capacity = 0
+0x033        else
+0x035            uint32_t _capacity_1 = this->stateMap._capacity
+0x035
+0x03b            while (_capacity_1 != 0)
+0x040                _capacity_1 -= 1
+0x040
+0x047                if (*(_entries + 0x10) != 0)
+0x049                    void* rsi_1 = *(_entries + 8)
+0x049
+0x050                    if (rsi_1 != 0)
+0x056                        sub_14128cf20(rsi_1 + 8)
+0x05c                        // a2
+0x060                        // this
+0x063                        ScrapHeap::Deallocate_140C03AC0(*(rsi_1 - 8), rsi_1 - 8)
+0x063
+0x069                    *(_entries + 0x10) = 0
+0x070                    BSFixedString::Release_140C28D40(self: _entries)
+0x070
+0x076                _entries = &_entries[0x18]
+0x076
+0x086        uint32_t _capacity = this->stateMap._capacity
+0x08a        this->stateMap._free = _capacity
+0x08e        this->stateMap._lastFreeIndex = _capacity
+0x099        BSTScrapHashMap<BSFixedString,Variable>::Cleanup_140909a40(
+0x099            &this->initialValuesMap._pad_08)
+0x0a6        BSFixedString::Release_140C28D40(self: &this->autoStateName)
+0x0af        sub_14128ce80(&this->stateMap._pad_08)
+0x0bc        sub_14128cf20(&this->memberFunctionsMap._pad_08)
+0x0c9        sub_14128cf20(&this->staticFunctionsMap._pad_08)
+0x0e0        sub_14128bd10(&this->propertiesMap._pad_08, nullsub_685_14128DE30, 1)
+0x0ed        sub_1412470d0(&this->variableSlotMap._pad_08)
+0x0fa        sub_1412470d0(&this->variableFlagsMap._pad_08)
+0x104        sub_14128cff0(&this->variableTypeMap._pad_08)
+0x10e        BSFixedString::Release_140C28D40(self: &this->docString)
+0x114        // a1
+0x118        sub_141285bf0(&this->userFlagMap._pad_08)
+0x11e        class BSScript::ObjectTypeInfo* _ptr = this->parentTypeInfo._ptr
+0x11e
+0x125        if (_ptr != 0)
+0x12a            uint32_t _refCount = _ptr->_refCount
+0x12a            _ptr->_refCount -= 1
+0x12a
+0x131            if (_refCount == 1)
+0x133                // typeInfo
+0x136                BSScript::ObjectTypeInfo::ReleaseData_141237240(_ptr)
+0x144                NiMemFree_14134A498(_ptr)
+0x144
+0x14a        // a1
+0x166        return BSFixedString::Release_140C28D40(self: &this->className) __tailcall

*/

			// TODO: stateMap does indeed take a pointer that is scrapheap allocated for value type. Teardown shows stateMap
			~LinkContext()
			{
				// DTOR shows this is cleared first
				for (auto& stateEntry : stateMap) {
					MemoryManager::GetSingleton()->GetThreadScrapHeap()->Deallocate(stateEntry.second);
					stateEntry.second = nullptr;
				}
				stateMap.clear();
			}

			// members
			bool                                                                                        valid;                // 00
			std::uint8_t                                                                                pad01;                // 01
			std::uint16_t                                                                               pad02;                // 02
			std::uint32_t                                                                               pad04;                // 04
			BSFixedString                                                                               className;            // 08
			BSTSmartPointer<ObjectTypeInfo>                                                             parentTypeInfo;       // 10
			std::uint32_t                                                                               userFlags;            // 18
			std::uint32_t                                                                               pad1C;                // 1C
			BSTScrapHashMap<BSFixedString, std::uint8_t>                                                userFlagMap;          // 20 - flag name to bit index
			BSFixedString                                                                               docString;            // 50
			BSTScrapHashMap<BSFixedString, TypeInfo>                                                    variableMap;          // 58
			BSTScrapHashMap<BSFixedString, std::uint32_t>                                               variableUserFlagMap;  // 88
			BSTScrapHashMap<BSFixedString, std::uint32_t>                                               variableIndexMap;     // B8
			BSTScrapHashMap<BSFixedString, PropertyTypeInfo>                                            propertyMap;          // E8
			BSTScrapHashMap<BSFixedString, BSTSmartPointer<IFunction>>                                  staticFuncMap;        // 118
			BSTScrapHashMap<BSFixedString, BSTSmartPointer<IFunction>>                                  memberFuncMap;        // 148
			BSTScrapHashMap<BSFixedString, BSTScrapHashMap<BSFixedString, BSTSmartPointer<IFunction>>*> stateMap;             // 178
			BSFixedString                                                                               autoStateName;        // 1A8
			BSTScrapHashMap<BSFixedString, Variable>                                                    initialValueMap;      // 1B0
		};
		static_assert(sizeof(LinkContext) == 0x1E0);
	}
}
