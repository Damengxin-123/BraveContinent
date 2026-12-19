#include "LxAccountSyncSubsystem.h"

#include "HttpModule.h"
#include "LxARPG/LxSource/Systems/LxGameInstanceSubsystem.h"
#include "LxARPG/LxSource/Systems/WorldInfo/LxWorldInfoManager.h"
#include "LxARPG/LxSource/Systems/SaveSystem/LxSaveManager.h"
#include "Interfaces/IHttpResponse.h"
#include "LxMainMenuSettings.h"
#include "Dom/JsonObject.h"
#include "JsonObjectConverter.h"
#include "Misc/SecureHash.h"
#include "Serialization/JsonSerializer.h"
#include "LxARPG/LxSource/Systems/LAN/LxLANSubsystem.h"
#include "LxMainMenuSubsystem.h"
#include "LxARPG/LxSource/Model/Item/DataType/ConstData/LxItemConstData.h"
#include "LxARPG/LxSource/Systems/SaveSystem/LxGameSaveData.h"
#include "LxARPG/LxSource/Systems/SaveSystem/LxInteractionSaveHelpers.h"

namespace
{
	/** 与本地登录服务一致的角色数据体积上限。 */
	constexpr int32 MaxCharacterArchiveBytes = 8 * 1024 * 1024;

	/** 登录服务仅在本机允许 HTTP，远程地址要求使用 HTTPS。 */
	FString GetServerAddress()
	{
		FString Address = GetDefault<ULxMainMenuSettings>()->LoginServerAddress.TrimStartAndEnd();
		while (Address.RemoveFromEnd(TEXT("/"))) {}
		if (Address.StartsWith(TEXT("https://")) && Address.Len() > 8 && !Address.Contains(TEXT("@"))) return Address;
		if (Address == TEXT("http://127.0.0.1")) return Address;
		const FString Prefix = TEXT("http://127.0.0.1:");
		if (!Address.StartsWith(Prefix)) return FString();
		const FString Port = Address.Mid(Prefix.Len());
		return Port.Len() > 0 && Port.Len() <= 5 && Port.IsNumeric() && FCString::Atoi(*Port) > 0
			&& FCString::Atoi(*Port) <= 65535 && !Port.Contains(TEXT(".")) && !Port.Contains(TEXT("+")) ? Address : FString();
	}

	/** 检查响应中可作为账号缓存名和访问头部的标识。 */
	bool IsHexString(const FString& Value, int32 Length)
	{
		if (Value.Len() != Length) return false;
		for (const TCHAR Character : Value)
			if (!FChar::IsHexDigit(Character)) return false;
		return true;
	}

	/** 校验服务返回的强 ETag。 */
	bool IsRevision(const FString& Value)
	{
		if (Value.Len() < 3 || Value.Len() > 21 || Value[0] != TEXT('"') || Value[Value.Len() - 1] != TEXT('"')) return false;
		for (int32 Index = 1; Index < Value.Len() - 1; ++Index)
			if (Value[Index] < TEXT('0') || Value[Index] > TEXT('9')) return false;
		return true;
	}

	/** 将好友请求和房间心跳编码为 JSON。 */
	FString EncodeFriendObject(const TSharedRef<FJsonObject>& Object)
	{
		FString Json;
		FJsonSerializer::Serialize(Object, TJsonWriterFactory<>::Create(&Json));
		return Json;
	}
}

FHttpRequestPtr ULxAccountSyncSubsystem::CreateFriendRequest(const FString& Path, const FString& Verb) const
{
	const FString Address = GetServerAddress();
	if (Address.IsEmpty() || Token.IsEmpty()) return nullptr;
	auto Request = FHttpModule::Get().CreateRequest();
	Request->SetURL(Address + TEXT("/v1/friends") + Path);
	Request->SetVerb(Verb);
	Request->SetHeader(TEXT("Authorization"), TEXT("Bearer ") + Token);
	Request->SetTimeout(4.00f);
	return Request;
}

void ULxAccountSyncSubsystem::RefreshFriends()
{
	if (bReadingFriends) { bReadFriendsAgain = true; return; }
	auto Request = CreateFriendRequest(FString(), TEXT("GET"));
	if (!Request) return;
	bReadingFriends = true;
	const FString RequestToken = Token;
	Request->OnProcessRequestComplete().BindWeakLambda(this,
		[this, RequestToken](FHttpRequestPtr, FHttpResponsePtr Response, bool bConnected)
	{
		bReadingFriends = false;
		if (RequestToken == Token)
		{
			TArray<TSharedPtr<FJsonValue>> Rows;
			if (bConnected && Response && Response->GetResponseCode() == 200 &&
				FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Response->GetContentAsString()), Rows))
			{
				Friends.Reset();
				for (const auto& Row : Rows)
				{
					const TSharedPtr<FJsonObject>* Object = nullptr;
					if (!Row || !Row->TryGetObject(Object) || !Object || !*Object) continue;
					FLxAccountFriend Friend;
					(*Object)->TryGetStringField(TEXT("id"), Friend.ID);
					(*Object)->TryGetStringField(TEXT("name"), Friend.Name);
					(*Object)->TryGetStringField(TEXT("state"), Friend.State);
					(*Object)->TryGetStringField(TEXT("map"), Friend.Map);
					(*Object)->TryGetStringField(TEXT("endpoint"), Friend.Endpoint);
					(*Object)->TryGetBoolField(TEXT("online"), Friend.bOnline);
					if (IsHexString(Friend.ID, 32)) Friends.Add(MoveTemp(Friend));
				}
			}
			else { Friends.Reset(); FriendStatus = TEXT("好友列表刷新失败，请重试。"); }
			OnFriendsChanged.Broadcast();
		}
		if (bReadFriendsAgain) { bReadFriendsAgain = false; RefreshFriends(); }
	});
	if (!Request->ProcessRequest())
	{
		bReadingFriends = false;
		FriendStatus = TEXT("好友列表请求未启动，请重试。");
		OnFriendsChanged.Broadcast();
	}
}

void ULxAccountSyncSubsystem::ChangeFriend(const FString& Action, const FString& Key, const FString& Value)
{
	if (Value.IsEmpty() || Value.Len() > 64 || bChangingFriend) return;
	auto Request = CreateFriendRequest(TEXT("/") + Action, TEXT("POST"));
	if (!Request) return;
	bChangingFriend = true;
	const auto Body = MakeShared<FJsonObject>();
	Body->SetStringField(Key, Value);
	Request->SetHeader(TEXT("Content-Type"), TEXT("application/json"));
	Request->SetContentAsString(EncodeFriendObject(Body));
	const FString RequestToken = Token;
	Request->OnProcessRequestComplete().BindWeakLambda(this,
		[this, Action, RequestToken](FHttpRequestPtr, FHttpResponsePtr Response, bool bConnected)
	{
		bChangingFriend = false;
		if (RequestToken != Token) return;
		const int32 Code = bConnected && Response ? Response->GetResponseCode() : 0;
		if (Code == 204)
		{
			FriendStatus = Action == TEXT("request") ? TEXT("好友邀请已发送。") :
				Action == TEXT("accept") ? TEXT("已添加好友。") : TEXT("好友关系已移除。");
			RefreshFriends();
		}
		else FriendStatus = Code == 404 ? TEXT("未找到该账号或邀请。") : TEXT("好友操作失败，请检查输入后重试。");
		OnFriendsChanged.Broadcast();
	});
	if (!Request->ProcessRequest())
	{
		bChangingFriend = false;
		FriendStatus = TEXT("好友请求未启动，请重试。");
		OnFriendsChanged.Broadcast();
	}
}

void ULxAccountSyncSubsystem::AddFriend(const FString& Name) { ChangeFriend(TEXT("request"), TEXT("name"), Name.TrimStartAndEnd()); }
void ULxAccountSyncSubsystem::AcceptFriend(const FString& ID) { ChangeFriend(TEXT("accept"), TEXT("id"), ID); }
void ULxAccountSyncSubsystem::RemoveFriend(const FString& ID) { ChangeFriend(TEXT("remove"), TEXT("id"), ID); }
void ULxAccountSyncSubsystem::UpdateFriendPresence() { NextHeartbeatAt = 0.00; }

FHttpRequestPtr ULxAccountSyncSubsystem::CreateDedicatedTicketRequest() const
{
	const FString Address = GetServerAddress();
	if (Address.IsEmpty() || Token.IsEmpty()) return nullptr;
	FHttpRequestPtr Request = FHttpModule::Get().CreateRequest();
	Request->SetURL(Address + TEXT("/v1/world-ticket"));
	Request->SetVerb(TEXT("POST"));
	Request->SetHeader(TEXT("Authorization"), TEXT("Bearer ") + Token);
	Request->SetTimeout(4.00f);
	return Request;
}

bool ULxAccountSyncSubsystem::IsDedicatedCredential(const FString& Value)
{
	return IsHexString(Value, 64);
}

void ULxAccountSyncSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	if (!IsRunningDedicatedServer()) HeartbeatTicker = FTSTicker::GetCoreTicker().AddTicker(
		FTickerDelegate::CreateUObject(this, &ThisClass::TickHeartbeat), 1.00f);
}

bool ULxAccountSyncSubsystem::TickHeartbeat(float)
{
	if (Token.IsEmpty()) return true;
	TickEnvironment();
	const double Now = FPlatformTime::Seconds();
	if (bOnline && Now - LastHeartbeatAt >= 30.00)
	{
		bOnline = false;
		OnLoginChanged.Broadcast();
	}
	const FString Address = GetServerAddress();
	if (HeartbeatRequest || Now < NextHeartbeatAt || Address.IsEmpty()) return true;
	NextHeartbeatAt = Now + 10.00;
	HeartbeatRequest = FHttpModule::Get().CreateRequest();
	HeartbeatRequest->SetURL(Address + TEXT("/v1/heartbeat"));
	HeartbeatRequest->SetVerb(TEXT("POST"));
	HeartbeatRequest->SetHeader(TEXT("Authorization"), TEXT("Bearer ") + Token);
	FString Endpoint;
	FString Map;
	if (const auto* LAN = GetGameInstance()->GetSubsystem<ULxLANSubsystem>()) LAN->GetFriendPresence(Endpoint, Map);
	const auto Room = MakeShared<FJsonObject>();
	Room->SetStringField(TEXT("endpoint"), Endpoint);
	Room->SetStringField(TEXT("map"), Map);
	HeartbeatRequest->SetHeader(TEXT("Content-Type"), TEXT("application/json"));
	HeartbeatRequest->SetContentAsString(EncodeFriendObject(Room));
	HeartbeatRequest->SetTimeout(4.00f);
	HeartbeatRequest->OnProcessRequestComplete().BindUObject(this, &ThisClass::HandleHeartbeat);
	FHttpRequestPtr Request = HeartbeatRequest;
	if (!Request->ProcessRequest()) HandleHeartbeat(Request, nullptr, false);
	return true;
}

void ULxAccountSyncSubsystem::HandleHeartbeat(FHttpRequestPtr Request, FHttpResponsePtr Response, bool bConnected)
{
	if (!HeartbeatRequest || Request != HeartbeatRequest) return;
	HeartbeatRequest.Reset();
	if (bConnected && Response && Response->GetResponseCode() == 200 && !Token.IsEmpty())
	{
		LastHeartbeatAt = FPlatformTime::Seconds();
		const bool bWasOnline = bOnline;
		bOnline = true;
		if (!bWasOnline) OnLoginChanged.Broadcast();
	}
	else if (bConnected && Response && Response->GetResponseCode() == 401 && bOnline)
	{
		bOnline = false;
		OnLoginChanged.Broadcast();
	}
}

bool ULxAccountSyncSubsystem::IsLoginRequired()
{
	return GetDefault<ULxMainMenuSettings>()->bRequireAccountLogin && !IsRunningDedicatedServer();
}

void ULxAccountSyncSubsystem::Deinitialize()
{
	FTSTicker::RemoveTicker(HeartbeatTicker);
	if (HeartbeatRequest)
	{
		HeartbeatRequest->OnProcessRequestComplete().Unbind();
		HeartbeatRequest->CancelRequest();
		HeartbeatRequest.Reset();
	}
	if (PendingLogin)
	{
		PendingLogin->OnProcessRequestComplete().Unbind();
		PendingLogin->CancelRequest();
		PendingLogin.Reset();
	}
	Token.Reset();
	OnLoginChanged.Clear();
	Super::Deinitialize();
}

bool ULxAccountSyncSubsystem::IsTestLoginAvailable() const
{
#if UE_BUILD_SHIPPING
	return false;
#else
	return IsLoginRequired() && GetServerAddress().StartsWith(TEXT("http://127.0.0.1"));
#endif
}

void ULxAccountSyncSubsystem::LoginForTesting()
{
#if !UE_BUILD_SHIPPING
	if (IsTestLoginAvailable())
	{
		Login(TEXT("brave-local-test"), TEXT("BraveLocalTest17880"));
	}
#endif
}

void ULxAccountSyncSubsystem::Login(const FString& Username, const FString& Password)
{
	if (PendingLogin || IsLoggedIn() || !IsLoginRequired()) return;
	const FString Address = GetServerAddress();
	const FString AccountName = Username.TrimStartAndEnd();
	if (Address.IsEmpty())
	{
		LoginStatus = NSLOCTEXT("AccountLogin", "InvalidServer", "登录服务器地址无效，请检查项目设置。");
		OnLoginChanged.Broadcast();
		return;
	}
	if (AccountName.IsEmpty() || Password.IsEmpty() || AccountName.Contains(TEXT("\n")) || Password.Contains(TEXT("\n")))
	{
		LoginStatus = NSLOCTEXT("AccountLogin", "MissingCredentials", "请输入账号和密码。");
		OnLoginChanged.Broadcast();
		return;
	}

	PendingLogin = FHttpModule::Get().CreateRequest();
	PendingLogin->SetURL(Address + TEXT("/v1/login"));
	PendingLogin->SetVerb(TEXT("POST"));
	PendingLogin->SetHeader(TEXT("Content-Type"), TEXT("text/plain; charset=utf-8"));
	PendingLogin->SetTimeout(8.00f);
	PendingLogin->SetContentAsString(AccountName + TEXT("\n") + Password);
	PendingLogin->OnProcessRequestComplete().BindUObject(this, &ThisClass::HandleLoginComplete);
	LoginStatus = NSLOCTEXT("AccountLogin", "SigningIn", "正在登录并读取角色存档…");
	OnLoginChanged.Broadcast();
	if (!PendingLogin->ProcessRequest())
		HandleLoginComplete(PendingLogin, nullptr, false);
}

void ULxAccountSyncSubsystem::HandleLoginComplete(FHttpRequestPtr Request, FHttpResponsePtr Response, bool bConnected)
{
	if (!PendingLogin || PendingLogin != Request) return;
	PendingLogin.Reset();
	const int32 Code = Response ? Response->GetResponseCode() : 0;
	if (bConnected && Code == 200 && Response->GetContent().Num() <= MaxCharacterArchiveBytes)
	{
		const FString ReceivedAccount = Response->GetHeader(TEXT("X-Account-ID"));
		const FString ReceivedToken = Response->GetHeader(TEXT("X-Session-Token"));
		const FString ReceivedRevision = Response->GetHeader(TEXT("ETag"));
		const bool bInitial = ReceivedRevision == TEXT("\"0\"");
		if (IsHexString(ReceivedAccount, 32) && IsHexString(ReceivedToken, 64) && IsRevision(ReceivedRevision)
			&& (bInitial == Response->GetContent().IsEmpty()))
		{
			AccountID = ReceivedAccount;
			Token = ReceivedToken;
			LastHeartbeatAt = FPlatformTime::Seconds();
			NextHeartbeatAt = LastHeartbeatAt;
			bOnline = true;
			Revision = ReceivedRevision;
			DownloadedArchive = Response->GetContentAsString();
			LoginStatus = FText::GetEmpty();
			OnLoginChanged.Broadcast();
			return;
		}
	}
	LoginStatus = Code == 401 ? NSLOCTEXT("AccountLogin", "Denied", "账号或密码错误。")
		: Code == 409 ? NSLOCTEXT("AccountLogin", "InWorld", "账号仍在专用服务器中，请等待保存离场。")
		: Code == 429 ? NSLOCTEXT("AccountLogin", "TooManyAttempts", "登录尝试过多，请稍后再试。")
		: NSLOCTEXT("AccountLogin", "Unavailable", "无法读取服务器角色存档，请检查连接后重试。");
	OnLoginChanged.Broadcast();
}

void ULxAccountSyncSubsystem::RejectArchive(const FString& Reason)
{
	bOnline = false;
	if (HeartbeatRequest)
	{
		HeartbeatRequest->OnProcessRequestComplete().Unbind();
		HeartbeatRequest->CancelRequest();
		HeartbeatRequest.Reset();
	}
	AccountID.Reset();
	Token.Reset();
	Revision.Reset();
	DownloadedArchive.Reset();
	LoginStatus = FText::FromString(Reason);
	OnLoginChanged.Broadcast();
}

bool ULxAccountSyncSubsystem::PrepareHostWorldSave(const FGuid& WorldID, const FGuid& CharacterID, const ULxGameSaveData* Data)
{
	HostWorldSave.Reset();
	if (!Data || !WorldID.IsValid() || !CharacterID.IsValid()) return false;
	const FString WorldKey = WorldID.ToString(EGuidFormats::Digits);
	auto Warehouses = MakeShared<FJsonObject>();
	for (const auto& Interaction : Data->Interactions)
		for (const auto& Node : Interaction.Value.Features)
		{
			if (Node.Value.InteractionType != ELxInteractionActionType::Warehouse) continue;
			TArray<FLxInteractionItemSaveRecord> Items;
			if (!LxInteractionSaveHelpers::ReadItemSlots(Node.Value, Items)) return false;
			TArray<TSharedPtr<FJsonValue>> Slots;
			for (const auto& Item : Items)
			{
				auto Entry = MakeShared<FJsonObject>();
				if (!FJsonObjectConverter::UStructToJsonObject(FLxInteractionItemSaveRecord::StaticStruct(),
					&Item, Entry, 0, CPF_Transient)) return false;
				Slots.Add(MakeShared<FJsonValueObject>(Entry));
			}
			const FString Identity = Interaction.Key.ToString() + TEXT("/") + Node.Key.ToString(EGuidFormats::Digits);
			const FTCHARToUTF8 IdentityUtf8(*Identity);
			FSHAHash Digest;
			FSHA1::HashBuffer(IdentityUtf8.Get(), IdentityUtf8.Length(), Digest.Hash);
			Warehouses->SetArrayField(WorldKey + TEXT(".") + Digest.ToString(), MoveTemp(Slots));
		}
	auto Host = MakeShared<FJsonObject>();
	Host->SetStringField(TEXT("id"), WorldKey);
	Host->SetStringField(TEXT("character"), CharacterID.ToString(EGuidFormats::Digits));
	Host->SetObjectField(TEXT("warehouses"), Warehouses);
	if (const auto* Location = Data->WorldState.FindPlayerLocation(CharacterID, true); Location && Location->IsValid())
	{
		auto SavedLocation = MakeShared<FJsonObject>();
		if (!FJsonObjectConverter::UStructToJsonObject(FLxPlayerLogoutLocation::StaticStruct(),
			Location, SavedLocation, 0, CPF_Transient)) return false;
		Host->SetObjectField(TEXT("location"), SavedLocation);
	}
	HostWorldSave = MoveTemp(Host);
	return true;
}

FHttpRequestPtr ULxAccountSyncSubsystem::EnvironmentRequest(const FGuid& WorldID, const FString& Verb) const
{
	const FString Address = GetServerAddress();
	if (!WorldID.IsValid() || Token.IsEmpty() || Address.IsEmpty()) return nullptr;
	auto Request = FHttpModule::Get().CreateRequest();
	Request->SetURL(Address + TEXT("/v1/worlds/") + WorldID.ToString(EGuidFormats::Digits) + TEXT("/environment"));
	Request->SetVerb(Verb);
	Request->SetHeader(TEXT("Authorization"), TEXT("Bearer ") + Token);
	Request->SetTimeout(4.00f);
	return Request;
}

bool ULxAccountSyncSubsystem::OpenWorldEnvironment(const FGuid& WorldID, ULxGameSaveData& Data)
{
	auto Request = EnvironmentRequest(WorldID,TEXT("GET"));
	if (!Request) return false;
	Request->ProcessRequestUntilComplete();
	const auto Reply = Request->GetResponse();
	if (!Reply || Reply->GetResponseCode()!=200 || !IsRevision(Reply->GetHeader(TEXT("ETag")))) return false;
	const FString Base = Reply->GetHeader(TEXT("ETag"));
	if (Base != TEXT("\"0\""))
	{
		TSharedPtr<FJsonObject> Body;
		const TSharedPtr<FJsonObject>* Time = nullptr;
		FLxWorldTimeSaveData Restored;
		if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Reply->GetContentAsString()),Body)
			|| !Body || !Body->TryGetObjectField(TEXT("time"),Time)
			|| !FJsonObjectConverter::JsonObjectToUStruct((*Time).ToSharedRef(),FLxWorldTimeSaveData::StaticStruct(),&Restored)
			|| !Restored.IsValid()) return false;
		Data.WorldTime = Restored;
		LxWeather::Evaluate(Restored.WeatherSeed, Restored.WeatherStart, Restored.TotalGameSeconds, Data.WeatherFronts);
	}
	EnvironmentWorld = WorldID;
	EnvironmentRevision = Base;
	EnvironmentWriter = FGuid::NewGuid().ToString(EGuidFormats::Digits);
	EnvironmentSequence = 0;
	NextEnvironmentAt = FPlatformTime::Seconds()+30.00;
	QueuedEnvironment.Reset();
	return true;
}

bool ULxAccountSyncSubsystem::SubmitWorldEnvironment(const FGuid& WorldID, const FLxWorldTimeSaveData& Time, bool bFinal)
{
	if (!WorldID.IsValid() || WorldID!=EnvironmentWorld || !Time.IsValid()) return false;
	auto Request = EnvironmentRequest(WorldID,TEXT("PUT"));
	if (!Request) return false;
	auto Body = MakeShared<FJsonObject>();
	Body->SetStringField(TEXT("writer"),EnvironmentWriter);
	Body->SetNumberField(TEXT("sequence"),++EnvironmentSequence);
	Body->SetObjectField(TEXT("time"),FJsonObjectConverter::UStructToJsonObject(Time));
	TArray<FLxWeatherFront> Active;
	LxWeather::Evaluate(Time.WeatherSeed,Time.WeatherStart,Time.TotalGameSeconds,Active);
	TArray<TSharedPtr<FJsonValue>> Fronts;
	for (const auto& Front : Active)
		Fronts.Add(MakeShared<FJsonValueObject>(FJsonObjectConverter::UStructToJsonObject(Front)));
	Body->SetArrayField(TEXT("fronts"),MoveTemp(Fronts));
	Request->SetHeader(TEXT("Content-Type"),TEXT("application/json"));
	Request->SetHeader(TEXT("If-Match"),EnvironmentRevision);
	Request->SetContentAsString(EncodeFriendObject(Body));
	if (!bFinal) { QueuedEnvironment = Request; return true; }
	QueuedEnvironment.Reset();
	Request->ProcessRequestUntilComplete();
	return Request->GetResponse() && Request->GetResponse()->GetResponseCode()==200;
}

void ULxAccountSyncSubsystem::TickEnvironment()
{
	if (QueuedEnvironment)
	{
		auto Request = MoveTemp(QueuedEnvironment);
		Request->OnProcessRequestComplete().BindWeakLambda(this, [this](FHttpRequestPtr, FHttpResponsePtr Reply, bool bConnected)
		{
			if (!bConnected || !Reply || Reply->GetResponseCode()!=200)
				UE_LOG(LogTemp, Warning, TEXT("房主地图周期环境快照未获得服务端确认。"));
		});
		Request->ProcessRequest();
		return;
	}
	if (!EnvironmentWorld.IsValid() || FPlatformTime::Seconds()<NextEnvironmentAt) return;
	const auto* Global = GetGameInstance()->GetSubsystem<ULxGameInstanceSubsystem>();
	const auto* Save = Global ? Global->GetSaveManager() : nullptr;
	if (!Save || Save->IsReadOnly() || !Save->GetSaveData() || !GetWorld() || GetWorld()->GetNetMode()==NM_Client
		|| Save->GetSaveData()->WorldState.WorldID!=EnvironmentWorld || !Global->GetWorldInfoManager()) return;
	NextEnvironmentAt = FPlatformTime::Seconds()+30.00;
	SubmitWorldEnvironment(EnvironmentWorld,Global->GetWorldInfoManager()->GetWorldTime(),false);
}

void ULxAccountSyncSubsystem::ClearHostWorldSave() { HostWorldSave.Reset(); }

bool ULxAccountSyncSubsystem::RequestWorldReward(const FString& Kind, const FString& Event,
	const TSharedRef<FJsonObject>& Rules, TFunction<void(bool, TArray<FLxItemQuote>)> Complete)
{
	const FString Address = GetServerAddress();
	const auto* Menu = GetGameInstance()->GetSubsystem<ULxMainMenuSubsystem>();
	const auto* Character = Menu ? Menu->GetSelectedCharacter() : nullptr;
	if (!bOnline || Address.IsEmpty() || Token.IsEmpty() || !Character || !Menu->GetSelectedWorldID().IsValid()) return false;
	auto Body = MakeShared<FJsonObject>();
	Body->SetStringField(TEXT("world"), Menu->GetSelectedWorldID().ToString(EGuidFormats::Digits));
	Body->SetStringField(TEXT("character"), Character->ID.ToString(EGuidFormats::Digits));
	Body->SetStringField(TEXT("source"), TEXT("world-rules"));
	Body->SetStringField(TEXT("event"), Event);
	Body->SetNumberField(TEXT("strength"), 1);
	Body->SetObjectField(TEXT("rules"), Rules);
	auto Request = FHttpModule::Get().CreateRequest();
	Request->SetURL(Address + TEXT("/v1/rewards/") + Kind);
	Request->SetVerb(TEXT("POST"));
	Request->SetHeader(TEXT("Authorization"), TEXT("Bearer ") + Token);
	Request->SetHeader(TEXT("Content-Type"), TEXT("application/json"));
	Request->SetContentAsString(EncodeFriendObject(Body));
	Request->SetTimeout(2.00f);
	Request->OnProcessRequestComplete().BindWeakLambda(this,
		[Complete = MoveTemp(Complete)](FHttpRequestPtr, FHttpResponsePtr Response, bool bConnected)
	{
		TArray<FLxItemQuote> Loot;
		TSharedPtr<FJsonObject> Result;
		const TArray<TSharedPtr<FJsonValue>>* Items = nullptr;
		if (!bConnected || !Response || Response->GetResponseCode() != 200 ||
			!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Response->GetContentAsString()), Result) ||
			!Result || !Result->TryGetArrayField(TEXT("items"), Items))
		{ Complete(false, {}); return; }
		for (const auto& Item : *Items)
		{
			const TSharedPtr<FJsonObject>* Entry = nullptr;
			FString Name;
			int32 Quantity = 0;
			if (!Item || !Item->TryGetObject(Entry) || !Entry || !*Entry ||
				!(*Entry)->TryGetStringField(TEXT("item"), Name) ||
				!(*Entry)->TryGetNumberField(TEXT("quantity"), Quantity) || Quantity <= 0) continue;
			const FGameplayTag Tag = FGameplayTag::RequestGameplayTag(FName(*Name), false);
			if (Tag.IsValid() && LxItemConfig::GetItemData(Tag)) Loot.Emplace(Tag, Quantity);
		}
		Complete(true, MoveTemp(Loot));
	});
	if (Request->ProcessRequest()) return true;
	Request->OnProcessRequestComplete().Unbind();
	return false;
}

bool ULxAccountSyncSubsystem::UploadCharacterArchive(const FString& Json, FString& OutError)
{
	const FString Address = GetServerAddress();
	if (Token.IsEmpty() || Address.IsEmpty() || !IsRevision(Revision))
	{
		OutError = TEXT("账号未登录，角色进度尚未同步。");
		return false;
	}
	FString Combined;
	if (HostWorldSave)
	{
		TSharedPtr<FJsonObject> Archive;
		if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Json), Archive) || !Archive)
		{
			OutError = TEXT("无法整理角色和仓库存档。");
			return false;
		}
		Archive->SetObjectField(TEXT("hostWorld"), HostWorldSave);
		Combined = EncodeFriendObject(Archive.ToSharedRef());
	}
	const FString& Payload = HostWorldSave ? Combined : Json;
	if (FTCHARToUTF8(*Payload).Length() > MaxCharacterArchiveBytes)
	{
		OutError = TEXT("角色档案超出同步大小上限。");
		return false;
	}
	const TSharedRef<IHttpRequest, ESPMode::ThreadSafe> Request = FHttpModule::Get().CreateRequest();
	Request->SetVerb(TEXT("PUT"));
	Request->SetURL(Address + TEXT("/v1/characters"));
	Request->SetHeader(TEXT("Content-Type"), TEXT("application/json"));
	Request->SetHeader(TEXT("Authorization"), TEXT("Bearer ") + Token);
	Request->SetHeader(TEXT("If-Match"), Revision);
	Request->SetTimeout(4.00f);
	Request->SetContentAsString(Payload);
	Request->ProcessRequestUntilComplete();
	const FHttpResponsePtr Response = Request->GetResponse();
	const int32 Code = Response ? Response->GetResponseCode() : 0;
	if (Code == 200 && IsRevision(Response->GetHeader(TEXT("ETag"))))
	{
		Revision = Response->GetHeader(TEXT("ETag"));
		DownloadedArchive = Json;
		OutError.Reset();
		return true;
	}
	OutError = Code == 412 ? TEXT("服务器存档已被其他会话更新，当前会话未覆盖它。")
		: Code == 401 ? TEXT("登录会话已失效，当前进度尚未同步。")
		: TEXT("同步角色存档失败，请检查登录服务器后重试保存。");
	return false;
}
