#include "RE/O/Object.h"

#include "RE/H/HandlePolicy.h"
#include "RE/I/IObjectHandlePolicy.h"
#include "RE/O/ObjectTypeInfo.h"
#include "RE/V/VirtualMachine.h"

static constexpr std::uintptr_t kPendingResetBit = 0x1;

namespace {}

namespace RE
{
	namespace BSScript
	{
		Object::Object(BSTSmartPointer<ObjectTypeInfo>& a_type, IObjectHandlePolicy* a_policy, uint32_t a_numProperties) :
			remainingPropsToInit(a_numProperties), type(a_type), currentState("")
		{
			constructed = 0;
			initialized = 0;
			valid = 0;
			owningStack = 0;
			// TODO: Direct set, should simplify handleRef logic
			handleRef.ChangeHandle(a_policy->EmptyHandle());

			// 0-init required to prevent cleanup of garbage variable data as they are changed/modified
			std::memset(variables, 0, sizeof(Variable) * type->GetTotalNumVariables());

			// Object CTOR sets the policy each time its created
			if (REL::Module::IsVR()) {
				static REL::Relocation<IObjectHandlePolicy**> handlePolicy{ REL::Offset(0x3422948) };
				*handlePolicy = a_policy;
			} else {
				static REL::Relocation<IObjectHandlePolicy**> handlePolicy{ REL::VariantID(527437, 414391, 0x3422948) };
				*handlePolicy = a_policy;
			}
		}

		Object::~Object()
		{
			// TODO: This is double-free, the automatic cleanup re-frees the same `BSTSmartPointer<ObjectTypeInfo>`, causing bugs
			// Doing manual clearing of problematic data up-front, prevent the double-free on inner members
			type = nullptr;
			currentState = "";
			Dtor();
		}

		void Object::Initialize()
		{
			// Setup valid, initial state and all variable types with their initial values
			valid = 1;

			auto currentType = type;

			bool stateAssigned = false;

			while (currentType != nullptr) {
				valid = valid && (currentType->linkedValid == ObjectTypeInfo::LinkValidState::kLinkedValid);

				if (!stateAssigned && currentType->HasAutoState()) {
					currentState = currentType->GetInitialStateName();
					stateAssigned = !currentState.empty();
				}

				currentType = currentType->parentTypeInfo;
			}

			if (valid) {
				// TODO: TLSTaskGuard of 0x16

				uint32_t                                     currentVariableIndex = 0;
				// Walk the type chain in reverse to construct all variables with their types
				std::stack<BSTSmartPointer<ObjectTypeInfo> > parentChain;
				currentType = type;
				while (currentType != nullptr) {
					parentChain.push(currentType);
					currentType = currentType->parentTypeInfo;
				}

				while (!parentChain.empty()) {
					currentType = parentChain.top();

					// Type must be preserved even if initial value for a variable does not exist
					for (auto& info : std::span(currentType->GetVariableIter(), currentType->GetNumVariables())) {
						variables[currentVariableIndex] = Variable(info.type);
						currentVariableIndex++;
					}
					for (auto& value : std::span(currentType->GetInitialValueIter(), currentType->GetNumInitalValues())) {
						variables[value.variableIndex] = value.initialValue;
					}

					parentChain.pop();
				}

				constructed = 1;
			}
		}

		VMHandle Object::GetHandle() const
		{
			using func_t = decltype(&Object::GetHandle);
			static REL::Relocation<func_t> func{ RELOCATION_ID(97463, 104247) };
			return func(this);
		}

		ObjectTypeInfo* Object::GetTypeInfo()
		{
			return type.get();
		}

		const ObjectTypeInfo* Object::GetTypeInfo() const
		{
			return type.get();
		}

		void* Object::Resolve(VMTypeID a_typeID) const
		{
			auto vm = Internal::VirtualMachine::GetSingleton();
			auto policy = vm ? vm->GetObjectHandlePolicy() : nullptr;
			auto myHandle = GetHandle();
			if (policy && policy->HandleIsType(a_typeID, myHandle) && policy->IsHandleObjectAvailable(myHandle)) {
				return policy->GetObjectForHandle(a_typeID, myHandle);
			} else {
				return nullptr;
			}
		}

		void Object::IncRef()
		{
			return handleRef.IncRef();
			using func_t = decltype(&Object::IncRef);
			static REL::Relocation<func_t> func{ RELOCATION_ID(97468, 104252) };
			return func(this);
		}

		std::uint32_t Object::DecRef()
		{
			return handleRef.DecRef();
			using func_t = decltype(&Object::DecRef);
			static REL::Relocation<func_t> func{ RELOCATION_ID(97469, 104253) };
			return func(this);
		}

		Variable* Object::GetProperty(const BSFixedString& a_name)
		{
			return const_cast<Variable*>(
				const_cast<const Object*>(this)->GetProperty(a_name));
		}

		const Variable* Object::GetProperty(const BSFixedString& a_name) const
		{
			constexpr auto INVALID = static_cast<std::uint32_t>(-1);

			auto idx = INVALID;
			for (auto cls = type.get(); cls && idx == INVALID; cls = cls->GetParent()) {
				idx = cls->GetPropertyIndex(a_name);
			}

			return idx != INVALID ? std::addressof(variables[idx]) : nullptr;
		}

		Variable* Object::GetVariable(const BSFixedString& a_name)
		{
			return const_cast<Variable*>(
				const_cast<const Object*>(this)->GetVariable(a_name));
		}

		const Variable* Object::GetVariable(const BSFixedString& a_name) const
		{
			constexpr auto INVALID = static_cast<std::uint32_t>(-1);

			auto          idx = INVALID;
			std::uint32_t offset = 0;
			for (auto cls = type.get(); cls; cls = cls->GetParent()) {
				const auto vars = cls->GetVariableIter();
				if (idx == INVALID) {
					if (vars) {
						for (std::uint32_t i = 0; i < cls->GetNumVariables(); i++) {
							const auto& var = vars[i];
							if (var.name == a_name) {
								idx = i;
								break;
							}
						}
					}
				} else {
					offset += cls->GetNumVariables();
				}
			}

			if (idx == INVALID) {
				return nullptr;
			}

			return std::addressof(variables[offset + idx]);
		}

		bool Object::TryLockToStack(Stack* a_stack) noexcept
		{
			std::uintptr_t expected = 0;
			auto           desired = reinterpret_cast<std::uintptr_t>(a_stack);

			if (owningStack.compare_exchange_strong(expected, desired)) {
				if (a_stack != nullptr) {
					auto _ = a_stack->IncRef();
				}
				return true;
			}

			const auto current = expected & ~kPendingResetBit;
			return current == desired;
		}

		void Object::UnlockFromStack(Stack* a_stack) noexcept
		{
			if (a_stack == nullptr) {
				return;
			}

			const auto target = reinterpret_cast<std::uintptr_t>(a_stack);
			auto       current = owningStack.load(std::memory_order_relaxed);

			while ((current & ~kPendingResetBit) == target) {
				// clear pointer, keep whatever the tag bit currently is
				const auto desired = current & kPendingResetBit;
				if (owningStack.compare_exchange_weak(current, desired)) {
					a_stack->DecRef();
					break;
				}
			}
		}

		// Lock
		void Object::LockPendingReset() noexcept
		{
			auto current = owningStack.load(std::memory_order_relaxed);
			while (!owningStack.compare_exchange_weak(current, current | kPendingResetBit)) {}
		}

		// Unlock
		void Object::UnlockPendingReset() noexcept
		{
			auto current = owningStack.load(std::memory_order_relaxed);
			while (!owningStack.compare_exchange_weak(current, current & ~kPendingResetBit)) {}
		}

		[[nodiscard]] BSTSmartPointer<Stack> Object::GetOwningStack() const noexcept
		{
			return BSTSmartPointer(reinterpret_cast<Stack*>(owningStack.load(std::memory_order_relaxed) & ~kPendingResetBit));
		}

		[[nodiscard]] bool Object::IsPendingReset() const noexcept
		{
			return (owningStack.load(std::memory_order_relaxed) & kPendingResetBit) != 0;
		}

		void Object::ReleaseProperties()
		{
			const auto variableCount = type->GetTotalNumVariables();

			for (size_t i = 0; i < variableCount; i++) {
				variables[i] = Variable();
			}
		}

		void Object::Dtor()
		{
			using func_t = decltype(&Object::Dtor);
			static REL::Relocation<func_t> func{ RELOCATION_ID(97462, 104246) };
			return func(this);
		}
	}
}