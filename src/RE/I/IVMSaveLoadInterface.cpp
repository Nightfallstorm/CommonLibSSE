// TODO: Should be in different CPP file

#include "RE/I/IVMSaveLoadInterface.h"

#include "RE/O/ObjectTypeInfo.h"

namespace RE
{
	namespace BSScript
	{
		void WritableTypeTable::RegisterType(BSTSmartPointer<ObjectTypeInfo>& a_type, IVMSaveLoadInterface* a_saveInterface)
		{
			auto* stringTable = a_saveInterface->GetWritableStringTable();

			BSTSmartPointer<ObjectTypeInfo> current = a_type;
			// TODO: Original logic does `GetOrCreateTypeTable`. Shouldn't be an issue with earlier logic already creating, but still a divergence

			while (current != nullptr) {
				// insert 0x1254750 + double 0x12554A0 retry == CLIB emplace (find first, grows itself)
				if (!typeTable->emplace(current->name, current).second) {
					break; // already registered, so its ancestors are too
				}

				stringTable->RegisterWritableString(current->name);

				auto* stringTableLocal = stringTable; // original passes the address of a local copy of the table pointer
				current->ForEachVariable(ObjectTypeInfo::WalkerMode::SelfOnly, [stringTableLocal](const BSFixedString& a_name, const TypeInfo& a_type) {
					stringTableLocal->RegisterWritableString(a_name);
					stringTableLocal->RegisterWritableString(a_type.TypeAsString());
					return true; // TODO: Should be kContinue over bool
				});

				current = current->parentTypeInfo; // then release the old
			}
		}
	}
}