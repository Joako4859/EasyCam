// IMFAttributes delegado en un almacen interno (patron de VCamSample, ver NOTICE).
#pragma once
#include <mfapi.h>
#include <mfidl.h>
#include <winrt/base.h>

namespace wcu {

template <class Interface>
struct AttributesBase : Interface {
protected:
    winrt::com_ptr<IMFAttributes> attributes_;
    AttributesBase() { winrt::check_hresult(MFCreateAttributes(attributes_.put(), 0)); }

public:
#define WCU_FORWARD(name, parameters, arguments) \
    STDMETHODIMP name parameters override { return attributes_->name arguments; }

    WCU_FORWARD(GetItem, (REFGUID k, PROPVARIANT* v), (k, v))
    WCU_FORWARD(GetItemType, (REFGUID k, MF_ATTRIBUTE_TYPE* t), (k, t))
    WCU_FORWARD(CompareItem, (REFGUID k, REFPROPVARIANT v, BOOL* r), (k, v, r))
    WCU_FORWARD(Compare, (IMFAttributes* a, MF_ATTRIBUTES_MATCH_TYPE t, BOOL* r), (a, t, r))
    WCU_FORWARD(GetUINT32, (REFGUID k, UINT32* v), (k, v))
    WCU_FORWARD(GetUINT64, (REFGUID k, UINT64* v), (k, v))
    WCU_FORWARD(GetDouble, (REFGUID k, double* v), (k, v))
    WCU_FORWARD(GetGUID, (REFGUID k, GUID* v), (k, v))
    WCU_FORWARD(GetStringLength, (REFGUID k, UINT32* n), (k, n))
    WCU_FORWARD(GetString, (REFGUID k, LPWSTR v, UINT32 s, UINT32* n), (k, v, s, n))
    WCU_FORWARD(GetAllocatedString, (REFGUID k, LPWSTR* v, UINT32* n), (k, v, n))
    WCU_FORWARD(GetBlobSize, (REFGUID k, UINT32* n), (k, n))
    WCU_FORWARD(GetBlob, (REFGUID k, UINT8* b, UINT32 s, UINT32* n), (k, b, s, n))
    WCU_FORWARD(GetAllocatedBlob, (REFGUID k, UINT8** b, UINT32* n), (k, b, n))
    WCU_FORWARD(GetUnknown, (REFGUID k, REFIID i, LPVOID* v), (k, i, v))
    WCU_FORWARD(SetItem, (REFGUID k, REFPROPVARIANT v), (k, v))
    WCU_FORWARD(DeleteItem, (REFGUID k), (k))
    WCU_FORWARD(DeleteAllItems, (), ())
    WCU_FORWARD(SetUINT32, (REFGUID k, UINT32 v), (k, v))
    WCU_FORWARD(SetUINT64, (REFGUID k, UINT64 v), (k, v))
    WCU_FORWARD(SetDouble, (REFGUID k, double v), (k, v))
    WCU_FORWARD(SetGUID, (REFGUID k, REFGUID v), (k, v))
    WCU_FORWARD(SetString, (REFGUID k, LPCWSTR v), (k, v))
    WCU_FORWARD(SetBlob, (REFGUID k, const UINT8* b, UINT32 n), (k, b, n))
    WCU_FORWARD(SetUnknown, (REFGUID k, IUnknown* u), (k, u))
    WCU_FORWARD(LockStore, (), ())
    WCU_FORWARD(UnlockStore, (), ())
    WCU_FORWARD(GetCount, (UINT32* n), (n))
    WCU_FORWARD(GetItemByIndex, (UINT32 i, GUID* k, PROPVARIANT* v), (i, k, v))
    WCU_FORWARD(CopyAllItems, (IMFAttributes* d), (d))
#undef WCU_FORWARD
};

}  // namespace wcu
