#include "RE/A/AutoPropGetFunction.h"
#include "RE/P/PropertyTypeInfo.h"

#include "RE/A/AutoPropSetFunction.h"

namespace RE
{
	namespace BSScript
	{
		void PropertyTypeInfo::GetGetFunction(BSTSmartPointer<IFunction>& a_outFunction)
		{
			if (getFunction != nullptr) {
				a_outFunction = getFunction;   // BSTSmartPointer::operator= handles incref-new/decref-old-maybe-delete
				return;
			}

			if (autoVarIndex != -1) {
				// TODO: TLSTaskGuard of 0x14

				const auto autoPropGetFunction = new AutoPropGetFunction(parentObjName, propertyName, type, autoVarIndex);

				a_outFunction = BSTSmartPointer<IFunction>(autoPropGetFunction);
			}
		}

		void PropertyTypeInfo::GetSetFunction(BSTSmartPointer<IFunction>& a_outFunction)
		{
			if (setFunction != nullptr) {
				a_outFunction = setFunction;   // BSTSmartPointer::operator= handles incref-new/decref-old-maybe-delete
				return;
			}

			if (autoVarIndex != -1) {
				// TODO: TLSTaskGuard of 0x14

				const auto autoPropSetFunction = new AutoPropSetFunction(parentObjName, propertyName, type, autoVarIndex);

				a_outFunction = BSTSmartPointer<IFunction>(autoPropSetFunction);
			}
		}
	}
}
