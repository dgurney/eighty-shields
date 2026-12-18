//! The game's derives: field listings for the value hash, original 32-bit
//! layouts, and save field lists.
//!
//! `#[derive(Fields)]` on a struct with named fields (the original class's
//! data members in declared order, `vtable` and bases such as `io` included)
//! writes:
//!
//! - `civ3_base::layout::OriginalLayout`: the original's layout, each field
//!   after the one before it at MSVC x86's alignment (a pointer or handle 4
//!   bytes). `#[layout(pack = 1)]` on the struct is `#pragma pack(1)`,
//!   `#[layout(size = 0x404)]` gives a size past the last field, and
//!   `#[layout(offset = 0x1c)]` on a field places it.
//! - `civ3_base::hash::Fields`: the fields' walk for the value hash. A
//!   field is hashed by value unless it says `#[hash(skip)]`,
//!   `#[hash(presence)]`, `#[hash(reference)]` or `#[hash(custom)]` (which
//!   the class's own walk hashes in its place).
//! - `civ3_base::hash::Visit`, the declared walk, unless the struct says
//!   `#[hash(custom)]` or a field does.
//! - `civ3_base::layout::SavedFields` and `SaveBytes`: the fields'
//!   transfers to and from a record's block, in the order and at the file
//!   offsets of the fields that say `#[save(at = 0x1c)]` (with `width = 4`
//!   where it is not the field's size), or of every field at its original
//!   offset where none does. `#[save(none)]` on the struct leaves them out,
//!   for a class no record holds.
#![forbid(unsafe_code)]

use proc_macro::TokenStream;
use proc_macro2::TokenStream as Tokens;
use quote::quote;
use syn::ext::IdentExt;
use syn::{
	Data, DeriveInput, Expr, Fields, Ident, LitStr, Type, parse_macro_input, spanned::Spanned,
};

#[derive(Clone, Copy, PartialEq)]
enum Hash {
	Value,
	Skip,
	Presence,
	Reference,
	Custom,
}

struct Field {
	ident: Ident,
	ty: Type,
	offset: Option<Expr>,
	hash: Hash,
	save: Option<(Expr, Option<Expr>)>,
}

#[derive(Default)]
struct Container {
	pack: Option<Expr>,
	size: Option<Expr>,
	custom_hash: bool,
	no_save: bool,
}

#[proc_macro_derive(Fields, attributes(layout, hash, save))]
pub fn derive_fields(input: TokenStream) -> TokenStream {
	let input = parse_macro_input!(input as DeriveInput);
	match fields(&input) {
		Ok(tokens) => tokens.into(),
		Err(error) => error.to_compile_error().into(),
	}
}

fn container(input: &DeriveInput) -> syn::Result<Container> {
	let mut c = Container::default();
	for attr in &input.attrs {
		if attr.path().is_ident("layout") {
			attr.parse_nested_meta(|meta| {
				if meta.path.is_ident("pack") {
					c.pack = Some(meta.value()?.parse()?);
				} else if meta.path.is_ident("size") {
					c.size = Some(meta.value()?.parse()?);
				} else {
					return Err(meta.error("expected `pack = N` or `size = N`"));
				}
				Ok(())
			})?;
		} else if attr.path().is_ident("hash") {
			attr.parse_nested_meta(|meta| {
				if meta.path.is_ident("custom") {
					c.custom_hash = true;
					Ok(())
				} else {
					Err(meta.error("expected `custom`"))
				}
			})?;
		} else if attr.path().is_ident("save") {
			attr.parse_nested_meta(|meta| {
				if meta.path.is_ident("none") {
					c.no_save = true;
					Ok(())
				} else {
					Err(meta.error("expected `none`"))
				}
			})?;
		}
	}
	Ok(c)
}

fn field(f: &syn::Field) -> syn::Result<Field> {
	let mut field = Field {
		ident: f.ident.clone().unwrap(),
		ty: f.ty.clone(),
		offset: None,
		hash: Hash::Value,
		save: None,
	};
	for attr in &f.attrs {
		if attr.path().is_ident("layout") {
			attr.parse_nested_meta(|meta| {
				if meta.path.is_ident("offset") {
					field.offset = Some(meta.value()?.parse()?);
					Ok(())
				} else {
					Err(meta.error("expected `offset = N`"))
				}
			})?;
		} else if attr.path().is_ident("hash") {
			attr.parse_nested_meta(|meta| {
				field.hash = if meta.path.is_ident("skip") {
					Hash::Skip
				} else if meta.path.is_ident("presence") {
					Hash::Presence
				} else if meta.path.is_ident("reference") {
					Hash::Reference
				} else if meta.path.is_ident("custom") {
					Hash::Custom
				} else {
					return Err(meta.error("expected `skip`, `presence`, `reference` or `custom`"));
				};
				Ok(())
			})?;
		} else if attr.path().is_ident("save") {
			let mut at = None;
			let mut width = None;
			attr.parse_nested_meta(|meta| {
				if meta.path.is_ident("at") {
					at = Some(meta.value()?.parse()?);
				} else if meta.path.is_ident("width") {
					width = Some(meta.value()?.parse()?);
				} else {
					return Err(meta.error("expected `at = N` or `width = N`"));
				}
				Ok(())
			})?;
			let Some(at) = at else {
				return Err(syn::Error::new(
					attr.span(),
					"a saved field gives its file offset: `at = N`",
				));
			};
			field.save = Some((at, width));
		}
	}
	Ok(field)
}

fn fields(input: &DeriveInput) -> syn::Result<Tokens> {
	let Data::Struct(data) = &input.data else {
		return Err(syn::Error::new(
			input.span(),
			"Fields is derived for a struct",
		));
	};
	let Fields::Named(named) = &data.fields else {
		return Err(syn::Error::new(
			input.span(),
			"Fields is derived for a struct with named fields",
		));
	};
	let container = container(input)?;
	let fields = named
		.named
		.iter()
		.map(field)
		.collect::<syn::Result<Vec<_>>>()?;

	let base = quote!(::civ3_base);
	let layout = quote!(#base::layout);
	let hash = quote!(#base::hash);
	let name = &input.ident;
	let name_text = LitStr::new(&name.to_string(), name.span());
	let (impl_generics, type_generics, where_clause) = input.generics.split_for_impl();
	let count = fields.len();
	let pack = container
		.pack
		.as_ref()
		.map_or(quote!(8), |pack| quote!(#pack));
	let size = container.size.as_ref().map_or(
		quote!(::core::option::Option::None),
		|size| quote!(::core::option::Option::Some(#size)),
	);

	let placements = fields.iter().map(|f| {
		let ty = &f.ty;
		let offset = f.offset.as_ref().map_or(
			quote!(::core::option::Option::None),
			|offset| quote!(::core::option::Option::Some(#offset)),
		);
		quote! {
			#layout::Placement {
				size: <#ty as #layout::OriginalLayout>::LAYOUT.size,
				align: <#ty as #layout::OriginalLayout>::LAYOUT.align,
				offset: #offset,
			}
		}
	});
	let field_layouts = fields.iter().enumerate().map(|(i, f)| {
		let ty = &f.ty;
		let text = LitStr::new(&f.ident.unraw().to_string(), f.ident.span());
		quote! {
			#layout::Field {
				name: #text,
				offset: Self::__CIV3_OFFSETS[#i],
				layout: &<#ty as #layout::OriginalLayout>::LAYOUT,
			}
		}
	});
	let explicit_saves = fields.iter().any(|f| f.save.is_some());
	let saves: Vec<Tokens> = fields
		.iter()
		.enumerate()
		.filter_map(|(i, f)| {
			let ty = &f.ty;
			let index = i as u32;
			let size = quote!(<#ty as #layout::OriginalLayout>::LAYOUT.size);
			if !explicit_saves {
				return Some(quote! {
					#layout::SaveField { field: #index, at: Self::__CIV3_OFFSETS[#i], width: #size }
				});
			}
			let (at, width) = f.save.as_ref()?;
			let width = width.as_ref().map_or(size, |width| quote!(#width));
			Some(quote!(#layout::SaveField { field: #index, at: #at, width: #width }))
		})
		.collect();
	let save_count = saves.len();

	let names: Vec<LitStr> = fields
		.iter()
		.map(|f| LitStr::new(&f.ident.unraw().to_string(), f.ident.span()))
		.collect();
	let walks = fields.iter().zip(&names).map(|(f, text)| {
		let ident = &f.ident;
		match f.hash {
			Hash::Value => quote! {
				match overrides.class(#text, #hash::Class::Value) {
					#hash::Class::Skip => {}
					_ => h.field(#text, &self.#ident),
				}
			},
			Hash::Presence => quote! {
				match overrides.class(#text, #hash::Class::Presence) {
					#hash::Class::Skip => {}
					_ => h.presence(#text, #hash::Presence::present(&self.#ident)),
				}
			},
			Hash::Reference => quote! {
				match overrides.class(#text, #hash::Class::Reference) {
					#hash::Class::Skip => {}
					#hash::Class::Presence => {
						h.presence(#text, !#hash::Reference::target(&self.#ident).is_null())
					}
					_ => h.reference(#text, #hash::Reference::target(&self.#ident)),
				}
			},
			Hash::Skip | Hash::Custom => quote! {
				let _ = overrides.class(#text, #hash::Class::Skip);
			},
		}
	});

	let custom_hash = container.custom_hash || fields.iter().any(|f| f.hash == Hash::Custom);
	let visit = (!custom_hash).then(|| {
		quote! {
			impl #impl_generics #hash::Visit for #name #type_generics #where_clause {
				fn visit(&self, h: &mut #hash::Hasher<'_>) {
					h.fields(self);
				}
			}
		}
	});

	let save = (!container.no_save).then(|| {
		let indices: Vec<u32> = (0..count as u32).collect();
		let idents: Vec<&Ident> = fields.iter().map(|f| &f.ident).collect();
		quote! {
			impl #impl_generics #layout::SavedFields for #name #type_generics #where_clause {
				fn save_field(&self, field: u32, from: u32, to: u32, out: &mut [u8]) {
					match field {
						#(#indices => #layout::SaveBytes::save_bytes(&self.#idents, from, to, out),)*
						_ => ::core::unreachable!("no field {field}"),
					}
				}
				fn load_field(&mut self, field: u32, from: u32, to: u32, input: &[u8]) {
					match field {
						#(#indices => #layout::SaveBytes::load_bytes(&mut self.#idents, from, to, input),)*
						_ => ::core::unreachable!("no field {field}"),
					}
				}
			}
			impl #impl_generics #layout::SaveBytes for #name #type_generics #where_clause {
				fn save_bytes(&self, from: u32, to: u32, out: &mut [u8]) {
					#layout::save_range(self, from, to, out);
				}
				fn load_bytes(&mut self, from: u32, to: u32, input: &[u8]) {
					#layout::load_range(self, from, to, input);
				}
			}
		}
	});

	// A class that is not generic has its layout evaluated, and so checked,
	// where it is declared.
	let check = input.generics.params.is_empty().then(|| {
		quote! {
			const _: () = {
				let _ = <#name as #layout::OriginalLayout>::LAYOUT;
			};
		}
	});

	Ok(quote! {
		impl #impl_generics #name #type_generics #where_clause {
			#[doc(hidden)]
			pub const __CIV3_OFFSETS: [u32; #count] = #layout::place([#(#placements),*], #pack);
			#[doc(hidden)]
			pub const __CIV3_FIELDS: [#layout::Field; #count] = [#(#field_layouts),*];
			#[doc(hidden)]
			pub const __CIV3_SAVES: [#layout::SaveField; #save_count] = [#(#saves),*];
		}

		impl #impl_generics #layout::OriginalLayout for #name #type_generics #where_clause {
			const LAYOUT: #layout::Layout = #layout::Layout {
				name: #name_text,
				size: #layout::struct_size(&Self::__CIV3_FIELDS, &Self::__CIV3_SAVES, #pack, #size),
				align: #layout::struct_align(&Self::__CIV3_FIELDS, #pack),
				shape: #layout::Shape::Struct {
					fields: &Self::__CIV3_FIELDS,
					saves: &Self::__CIV3_SAVES,
				},
			};
		}

		impl #impl_generics #hash::Fields for #name #type_generics #where_clause {
			const NAMES: &'static [&'static str] = &[#(#names),*];
			fn visit_fields_with(&self, h: &mut #hash::Hasher<'_>, overrides: &#hash::Overrides<'_>) {
				overrides.check(Self::NAMES);
				#(#walks)*
			}
		}

		#visit
		#save
		#check
	})
}

#[cfg(test)]
mod tests {
	use super::fields;
	use syn::parse_quote;

	fn error(input: syn::DeriveInput) -> String {
		fields(&input).unwrap_err().to_string()
	}

	#[test]
	fn refuses_what_it_cannot_list() {
		assert_eq!(
			error(parse_quote!(
				enum E {
					A,
				}
			)),
			"Fields is derived for a struct"
		);
		assert_eq!(
			error(parse_quote!(
				struct T(i32);
			)),
			"Fields is derived for a struct with named fields"
		);
		assert_eq!(
			error(parse_quote!(
				struct S {
					#[hash(sometimes)]
					a: i32,
				}
			)),
			"expected `skip`, `presence`, `reference` or `custom`"
		);
		assert_eq!(
			error(parse_quote!(
				struct S {
					#[save(width = 4)]
					a: i32,
				}
			)),
			"a saved field gives its file offset: `at = N`"
		);
		assert_eq!(
			error(parse_quote!(
				#[layout(align = 4)]
				struct S {
					a: i32,
				}
			)),
			"expected `pack = N` or `size = N`"
		);
		assert_eq!(
			error(parse_quote!(
				struct S {
					#[layout(at = 4)]
					a: i32,
				}
			)),
			"expected `offset = N`"
		);
	}

	#[test]
	fn writes_the_walk_the_layout_and_the_transfers() {
		let tokens = fields(&parse_quote! {
			#[layout(pack = 1, size = 0x10)]
			struct S {
				r#type: Vtable,
				#[hash(reference)]
				owner: Option<Handle<S>>,
				#[save(at = 0x8)]
				#[layout(offset = 0x8)]
				count: i32,
			}
		})
		.unwrap()
		.to_string();
		for part in [
			"impl :: civ3_base :: layout :: OriginalLayout for S",
			"impl :: civ3_base :: hash :: Fields for S",
			"impl :: civ3_base :: hash :: Visit for S",
			"impl :: civ3_base :: layout :: SavedFields for S",
			"const NAMES : & 'static [& 'static str] = & [\"type\" , \"owner\" , \"count\"]",
			"h . reference (\"owner\" , :: civ3_base :: hash :: Reference :: target (& self . owner))",
			"offset : :: core :: option :: Option :: Some (0x8)",
			"[:: civ3_base :: layout :: SaveField { field : 2u32 , at : 0x8 ,",
			"Some (0x10)",
		] {
			assert!(tokens.contains(part), "no {part} in {tokens}");
		}

		// A custom field leaves the walk to the class; no record, no
		// transfers.
		let tokens = fields(&parse_quote! {
			#[save(none)]
			struct G<T> where T: Copy {
				#[hash(custom)]
				items: T,
			}
		})
		.unwrap()
		.to_string();
		assert!(!tokens.contains("Visit for"), "{tokens}");
		assert!(!tokens.contains("SavedFields"), "{tokens}");
		assert!(
			tokens.contains("impl < T > :: civ3_base :: hash :: Fields for G < T > where T : Copy"),
			"{tokens}"
		);
	}
}
