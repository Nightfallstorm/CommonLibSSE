#include "RE/O/ObjectTypeInfo.h"

#include "../../../../PapyrusNative/src/PCH.h"
#include "RE/I/IFunction.h"

namespace RE
{
	namespace BSScript
	{
		class ErrorLogger;

		ObjectTypeInfo::ObjectTypeInfo(const BSFixedString& a_className)
		{
			name = a_className;
			parentTypeInfo = nullptr;
			docString = "";

			linkedValid = LinkValidState::kNotLinked;
			userFlagCount = 0;
			variableCount = 0;
			variableUserFlagCount = 0;
			unk_20_24 = -1;
			initialValueCount = 0;
			propertyCount = 0;
			staticFunctionCount = 0;
			unk_24_29 = -1;
			emptyStateMemberFunctionCount = 0;
			namedStateCount = 0;
			autoStateIndex = 0;
			unk28_25 = -1;
			data = nullptr;
		}

		BSFixedString ObjectTypeInfo::UserFlagInfo::GetUserFlag() const
		{
			auto sanitizedType = data & ~kSetOnObject;
			return *reinterpret_cast<BSFixedString*>(&sanitizedType);
		}

		auto ObjectTypeInfo::NamedStateInfo::GetFuncIter()
			-> Func*
		{
			return reinterpret_cast<Func*>((std::uintptr_t)this + memberFunctionOffset);
		}

		auto ObjectTypeInfo::NamedStateInfo::GetFuncIter() const
			-> const Func*
		{
			return reinterpret_cast<const Func*>((std::uintptr_t)this + memberFunctionOffset);
		}

		ObjectTypeInfo::~ObjectTypeInfo()
		{
			// engine 0x141237240: Clear(false), then docString, parentTypeInfo and name are released (the members' own destructors do that here)
			Clear(false);
		}

		const char* ObjectTypeInfo::GetName() const
		{
			return name.c_str();
		}

		ObjectTypeInfo* ObjectTypeInfo::GetParent()
		{
			return parentTypeInfo.get();
		}

		const ObjectTypeInfo* ObjectTypeInfo::GetParent() const
		{
			return parentTypeInfo.get();
		}

		TypeInfo::RawType ObjectTypeInfo::GetRawType() const
		{
			return stl::unrestricted_cast<TypeInfo::RawType>(this);
		}

		auto ObjectTypeInfo::GetUnlinkedFunctionIter()
			-> UnlinkedNativeFunction*
		{
			return reinterpret_cast<UnlinkedNativeFunction*>(data);
		}

		auto ObjectTypeInfo::GetUnlinkedFunctionIter() const
			-> const UnlinkedNativeFunction*
		{
			return reinterpret_cast<const UnlinkedNativeFunction*>(data);
		}

		auto ObjectTypeInfo::GetUserFlagIter()
			-> UserFlagInfo*
		{
			return reinterpret_cast<UserFlagInfo*>(data);
		}

		auto ObjectTypeInfo::GetUserFlagIter() const
			-> const UserFlagInfo*
		{
			return reinterpret_cast<const UserFlagInfo*>(data);
		}

		std::uint32_t ObjectTypeInfo::GetTotalNumVariables() const
		{
			auto numVars = GetNumVariables();
			for (auto iter = GetParent(); iter; iter = iter->GetParent()) {
				numVars += iter->GetNumVariables();
			}
			return numVars;
		}

		auto ObjectTypeInfo::GetVariableIter()
			-> VariableInfo*
		{
			return reinterpret_cast<VariableInfo*>(GetUserFlagIter() + GetNumUserFlags());
		}

		auto ObjectTypeInfo::GetVariableIter() const
			-> const VariableInfo*
		{
			return reinterpret_cast<const VariableInfo*>(GetUserFlagIter() + GetNumUserFlags());
		}

		auto ObjectTypeInfo::GetInitialValueIter()
			-> InitialValueInfo*
		{
			return reinterpret_cast<InitialValueInfo*>(GetVariableIter() + GetNumVariables());
		}

		auto ObjectTypeInfo::GetInitialValueIter() const
			-> const InitialValueInfo*
		{
			return reinterpret_cast<const InitialValueInfo*>(GetVariableIter() + GetNumVariables());
		}

		auto ObjectTypeInfo::GetPropertyIter()
			-> PropertyInfo*
		{
			return reinterpret_cast<PropertyInfo*>(GetInitialValueIter() + GetNumInitalValues());
		}

		auto ObjectTypeInfo::GetPropertyIter() const
			-> const PropertyInfo*
		{
			return reinterpret_cast<const PropertyInfo*>(GetInitialValueIter() + GetNumInitalValues());
		}

		auto ObjectTypeInfo::GetGlobalFuncIter()
			-> GlobalFuncInfo*
		{
			return reinterpret_cast<GlobalFuncInfo*>(GetPropertyIter() + GetNumProperties());
		}

		auto ObjectTypeInfo::GetGlobalFuncIter() const
			-> const GlobalFuncInfo*
		{
			return reinterpret_cast<const GlobalFuncInfo*>(GetPropertyIter() + GetNumProperties());
		}

		auto ObjectTypeInfo::GetMemberFuncIter()
			-> MemberFuncInfo*
		{
			return reinterpret_cast<MemberFuncInfo*>(GetGlobalFuncIter() + GetNumGlobalFuncs());
		}

		auto ObjectTypeInfo::GetMemberFuncIter() const
			-> const MemberFuncInfo*
		{
			return reinterpret_cast<const MemberFuncInfo*>(GetGlobalFuncIter() + GetNumGlobalFuncs());
		}

		auto ObjectTypeInfo::GetNamedStateIter()
			-> NamedStateInfo*
		{
			return reinterpret_cast<NamedStateInfo*>(GetMemberFuncIter() + GetNumMemberFuncs());
		}

		auto ObjectTypeInfo::GetNamedStateIter() const
			-> const NamedStateInfo*
		{
			return reinterpret_cast<const NamedStateInfo*>(GetMemberFuncIter() + GetNumMemberFuncs());
		}

		std::uint32_t ObjectTypeInfo::GetPropertyIndex(const BSFixedString& a_name) const
		{
			const auto props = GetPropertyIter();
			if (props) {
				for (std::uint32_t i = 0; i < GetNumProperties(); ++i) {
					const auto& prop = props[i];
					if (prop.name == a_name) {
						return prop.info.autoVarIndex;
					}
				}
			}
			return static_cast<std::uint32_t>(-1);
		}

		bool ObjectTypeInfo::BindNativeMethod(IFunction* a_nativeFunc, ErrorLogger* a_logger)
		{
			using func_t = decltype(&ObjectTypeInfo::BindNativeMethod);
			static REL::Relocation<func_t> func{ REL::VariantID(97540, 104325, 0x1272b70) };
			return func(this, a_nativeFunc, a_logger);
		}

		bool ObjectTypeInfo::LookupMemberVariable(VariableInfo& a_nameOut, std::uint32_t a_slot)
		{
			auto type = BSTSmartPointer(this);
			while (type) {
				const auto         parent = type->parentTypeInfo;
				const std::uint32_t parentTotal = parent ? parent->GetTotalNumVariables() : 0;
				if (a_slot >= parentTotal) {
					a_slot -= parentTotal;
					if (a_slot < type->GetNumVariables()) {
						a_nameOut = type->GetVariableIter()[a_slot];
						return true;
					}
					return false;
				}
				type = parent;
			}
			return false;
		}

		bool ObjectTypeInfo::LookupMemberFunction(const BSFixedString& a_stateName, const BSFixedString& a_fnName, BSTSmartPointer<IFunction>& a_outFunc, bool requireLinked)
		{
			a_outFunc = nullptr;
			if (linkedValid == LinkValidState::kLinkedValid || (!requireLinked && linkedValid == LinkValidState::kLinkedInvalid)) {
				if (!a_stateName.empty()) {
					for (size_t i = 0; i < GetNumNamedStates(); i++) {
						if (const auto& stateInfo = GetNamedStateIter()[i]; stateInfo.name == a_stateName) {
							for (size_t i = 0; i < stateInfo.GetNumFuncs(); i++) {
								if (auto& [func] = stateInfo.GetFuncIter()[i]; func->GetName() == a_fnName) {
									a_outFunc = func;
									return true;
								}
							}
						}
					}
				} else {
					for (size_t i = 0; i < GetNumMemberFuncs(); i++) {
						if (const auto& [func] = GetMemberFuncIter()[i]; func->GetName() == a_fnName) {
							a_outFunc = func;
							return true;
						}
					}
				}

			} else if (linkedValid == LinkValidState::kNotLinked && !requireLinked) {
				auto unlinkedFunction = GetUnlinkedFunctionIter();
				while (unlinkedFunction != nullptr) {
					auto func = unlinkedFunction->func;
					if (func->GetName() == a_fnName && func->GetStateName() == a_stateName && !func->GetIsStatic()) {
						a_outFunc = func;
						return true;
					}
					unlinkedFunction = unlinkedFunction->next;
				}
			}

			return false;
		}

		bool ObjectTypeInfo::LookupStaticFunction(const BSFixedString& a_fnName, BSTSmartPointer<IFunction>& a_outFunc, const bool requireLinked)
		{
			a_outFunc = nullptr;
			if (linkedValid == LinkValidState::kLinkedValid || (!requireLinked && linkedValid == LinkValidState::kLinkedInvalid)) {
				for (size_t i = 0; i < GetNumGlobalFuncs(); i++) {
					if (const auto& [func] = GetGlobalFuncIter()[i]; func->GetName() == a_fnName) {
						a_outFunc = func;
						return true;
					}
				}
			} else if (linkedValid == LinkValidState::kNotLinked && !requireLinked) {
				auto unlinkedFunction = GetUnlinkedFunctionIter();
				while (unlinkedFunction != nullptr) {
					auto func = unlinkedFunction->func;
					if (func->GetName() == a_fnName && func->GetIsStatic()) {
						a_outFunc = func;
						return true;
					}
					unlinkedFunction = unlinkedFunction->next;
				}
			}

			return false;
		}

		void ObjectTypeInfo::Clear(bool a_keepNativeFunctions)
		{
			// the engine sets TLS task flag 0x17 for the whole call
			auto*       tls = GetStaticTLSData();
			const auto  originalFlag = tls->taskFlag;
			tls->taskFlag = 0x17;

			UnlinkedNativeFunction* nativeList = nullptr;

			// destroys one function slot, first moving natives onto the unlinked list when asked to
			const auto releaseFunc = [&](BSTSmartPointer<IFunction>& a_func) {
				if (a_keepNativeFunctions && a_func->GetIsNative()) {
					auto* node = static_cast<UnlinkedNativeFunction*>(RE::malloc(sizeof(UnlinkedNativeFunction)));
					// the engine drops the whole list if this allocation fails
					if (!node) {
						nativeList = nullptr;
					} else {
						node->next = nativeList;
						new (&node->func) BSTSmartPointer<IFunction>(a_func);
						nativeList = node;
					}
				}
				std::destroy_at(&a_func);
			};

			if (linkedValid == LinkValidState::kLinkedInvalid || linkedValid == LinkValidState::kLinkedValid) {
				for (auto *it = GetUserFlagIter(), *end = it + GetNumUserFlags(); it != end; ++it) {
					it->data &= ~UserFlagInfo::kSetOnObject;
					std::destroy_at(reinterpret_cast<BSFixedString*>(&it->data));
				}
				for (auto *it = GetVariableIter(), *end = it + GetNumVariables(); it != end; ++it) {
					std::destroy_at(&it->name);
				}
				for (auto *it = GetInitialValueIter(), *end = it + GetNumInitalValues(); it != end; ++it) {
					std::destroy_at(&it->initialValue);
				}
				for (auto *it = GetPropertyIter(), *end = it + GetNumProperties(); it != end; ++it) {
					std::destroy_at(it);  // docString, setFunction, getFunction, propertyName, parentObjName, name
				}
				for (auto *it = GetGlobalFuncIter(), *end = it + GetNumGlobalFuncs(); it != end; ++it) {
					releaseFunc(it->func);
				}
				for (auto *it = GetMemberFuncIter(), *end = it + GetNumMemberFuncs(); it != end; ++it) {
					releaseFunc(it->func);
				}
				for (auto *state = GetNamedStateIter(), *end = state + GetNumNamedStates(); state != end; ++state) {
					for (auto *fn = state->GetFuncIter(), *fnEnd = fn + state->GetNumFuncs(); fn != fnEnd; ++fn) {
						releaseFunc(fn->func);
					}
					std::destroy_at(&state->name);
				}
				RE::free(data);
				data = nativeList;
			} else if (!a_keepNativeFunctions) {
				for (auto* node = GetUnlinkedFunctionIter(); node != nullptr;) {
					auto* next = node->next;
					std::destroy_at(&node->func);
					RE::free(node);
					node = next;
				}
				data = nullptr;
			}

			docString = "";

			linkedValid = LinkValidState::kNotLinked;
			userFlagCount = 0;
			variableCount = 0;
			variableUserFlagCount = 0;
			initialValueCount = 0;
			propertyCount = 0;
			staticFunctionCount = 0;
			emptyStateMemberFunctionCount = 0;
			namedStateCount = 0;
			autoStateIndex = 0;

			if (!a_keepNativeFunctions) {
				name = "";
				parentTypeInfo = nullptr;
			}

			tls->taskFlag = originalFlag;
		}

		[[nodiscard]] bool ObjectTypeInfo::HasAutoState() const noexcept
		{
			return autoStateIndex < namedStateCount;
		}

		const BSFixedString ObjectTypeInfo::GetInitialStateName() const
		{
			if (linkedValid == LinkValidState::kLinkedValid && HasAutoState()) {
				return GetNamedStateIter()[autoStateIndex].name;
			}
			return "";
		}

		bool ObjectTypeInfo::GetPropertyInfo(const char* a_propertyName, BSTSmartPointer<ObjectTypeInfo>& a_outType, PropertyTypeInfo& a_outInfo)
		{
			const BSFixedString propertyName = a_propertyName != nullptr ? a_propertyName : "";
			for (auto type = this; type != nullptr; type = type->parentTypeInfo.get()) {
				if (const auto* info = type->GetProperty(propertyName, true)) {
					a_outInfo = *info;
					a_outType = BSTSmartPointer(type);
					return true;
				}
			}
			a_outInfo = {};
			return false;
		}

		void ObjectTypeInfo::ReleaseData()
		{
			using func_t = decltype(&ObjectTypeInfo::ReleaseData);
			static REL::Relocation<func_t> func{ RELOCATION_ID(97538, 104323) };
			return func(this);
		}
	}
}
